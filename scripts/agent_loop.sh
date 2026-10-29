#!/usr/bin/env bash
# Autonomous loop driver for the Crystal backend.
#
# The agent (default: `crystalizer`) works one frontier item per turn. This
# script keeps the turns coming, and owns the things a model should not be
# trusted with: a clean starting tree, independent gate re-runs, full-corpus
# measurement, progress/stall detection, and hard stop conditions.
#
# Usage:
#   LOOP_MAX_ITERS=40 bash scripts/agent_loop.sh
#   bash scripts/agent_loop.sh --dry-run   # print resolved agent/model/session
#
# Every knob is LOOP_-prefixed because names like AGENT and SESSION are already
# used by some harness environments; an inherited AGENT=1 would otherwise pick
# the wrong agent.
#
# Environment:
#   LOOP_AGENT          agent id                  (default: crystalizer)
#   LOOP_SESSION        session id (default: a fresh ses_crystalizerloop_<timestamp>
#                       per driver start; set it to resume a specific session)
#   LOOP_MAX_ITERS      turn cap                  (default: 40)
#   LOOP_CORPUS_EVERY   corpus run every N turns  (default: 5)
#   LOOP_CORPUS_FULL    force a full (non-delta) corpus run (default: 0)
#   LOOP_CORPUS_FULL_EVERY  full run every N corpus cycles, 0 = never (default: 20)
#   LOOP_CORPUS_JOBS    parallel crystal builds   (default: all cores)
#   LOOP_RUN_TIMEOUT    per-turn timeout          (default: 4h)
#   LOOP_STALL_LIMIT    corpus cycles without gains before stopping (default: 3)
#   LOOP_FAIL_LIMIT     consecutive failed turns before stopping (default: 3)
#   LOOP_MAX_SECONDS    wall-clock cap, 0 = off   (default: 0)
#   LOOP_MODEL          provider/model[#variant]; overrides the agent file's pin
#                       (the driver passes --model every turn, because a session
#                       keeps its own model and would otherwise ignore the pin)
#
# Stop: `touch .agent-loop/STOP` (checked between turns, and by the agent each
# turn). The driver never deletes that file.
#
# Exit codes: 0 goal met or STOP; 2 iteration/wall-clock cap; 3 stalled;
#             4 repeated corpus regressions; 5 repeated failed turns;
#             1 setup error.
set -uo pipefail

usage() { awk 'NR>1 { if (/^#/) print; else exit }' "$0"; }

DRY_RUN=0
case "${1:-}" in
  -h|--help) usage; exit 0 ;;
  --dry-run|--check) DRY_RUN=1 ;;
  "") ;;
  *) echo "usage: agent_loop.sh [--dry-run|--help]" >&2; exit 2 ;;
esac

cd "$(git rev-parse --show-toplevel)" || exit 1

AGENT="${LOOP_AGENT:-crystalizer}"
# A fresh session per driver start. The long-lived ses_crystalizerloop session
# accumulated 80+ iterations of tool output and the provider began rejecting it
# with "Provider blocked the response"; a fresh session with the same agent and
# model works. The STATE.md handoff carries what the next turn needs, so rotating
# the transcript costs nothing. Set LOOP_SESSION to resume one specific session.
SESSION="${LOOP_SESSION:-ses_crystalizerloop_$(date +%Y%m%d_%H%M%S)}"
MAX_ITERS="${LOOP_MAX_ITERS:-40}"
CORPUS_EVERY="${LOOP_CORPUS_EVERY:-5}"
CORPUS_JOBS="${LOOP_CORPUS_JOBS:-$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 8)}"
# A `crystal build --release` peaks around 1 GiB. The host can be busy with a
# local model server (77 GiB RSS observed), and 24 parallel builds then become
# OOM-killed BUILDTIMEOUTs that look like PASS regressions. Cap by what is
# actually available; LOOP_CORPUS_JOBS is an upper bound, not a guarantee.
if [ -r /proc/meminfo ]; then
  avail_mb=$(awk '/MemAvailable/{print int($2/1024)}' /proc/meminfo)
  mem_jobs=$((avail_mb / 1024))
  [ "$mem_jobs" -lt 1 ] && mem_jobs=1
  [ "$mem_jobs" -lt "$CORPUS_JOBS" ] && CORPUS_JOBS=$mem_jobs
fi
RUN_TIMEOUT="${LOOP_RUN_TIMEOUT:-4h}"
STALL_LIMIT="${LOOP_STALL_LIMIT:-3}"
FAIL_LIMIT="${LOOP_FAIL_LIMIT:-3}"
MAX_SECONDS="${LOOP_MAX_SECONDS:-0}"
MODEL="${LOOP_MODEL:-}"

LOGDIR=".agent-loop/logs"
ARCHIVE=".agent-loop/corpus"
HISTORY="$ARCHIVE/history.tsv"
START=$(date +%s)

say() { printf '[agent-loop %s] %s\n' "$(date +%H:%M:%S)" "$*"; }
die() { say "ERROR: $*" >&2; exit 1; }

# --- setup checks -------------------------------------------------------------

command -v opencode >/dev/null 2>&1 || die "opencode is not on PATH"
command -v crystal >/dev/null 2>&1 || die "crystal is not on PATH (the corpus needs it)"
command -v git >/dev/null 2>&1 || die "git is not on PATH"
[ -f ".opencode/agents/$AGENT.md" ] || say "warning: no .opencode/agents/$AGENT.md"

# A session stores its own selected model, and selecting an agent does not
# change it. Reusing a loop session created earlier therefore keeps the old
# model even when the agent file pins a new one -- which is exactly how a
# session created with a free model kept failing after the agent was pinned.
# Resolve the pin here and pass --model on every turn; LOOP_MODEL still wins.
if [ -z "$MODEL" ] && [ -f ".opencode/agents/$AGENT.md" ]; then
  MODEL=$(sed -n 's/^model:[[:space:]]*//p' ".opencode/agents/$AGENT.md" | head -1)
fi

mkdir -p "$LOGDIR" "$ARCHIVE"
[ -f "$HISTORY" ] || printf 'timestamp\tpass\tdiff\texitdiff\tbuildfail\tbuildtimeout\trefused\tfixable\tcorpus_gate_rc\tinventory_rc\n' > "$HISTORY"
# Count corpus runs from the archive history so LOOP_CORPUS_FULL_EVERY survives a
# driver restart instead of resetting to 1.
corpus_runs=$(($(wc -l < "$HISTORY") - 1))
[ "$corpus_runs" -lt 0 ] && corpus_runs=0

# The loop commits every green step. A dirty base would blur what an iteration
# changed, and the first bail-out would be indistinguishable from pre-existing
# work. One checkpoint, then the loop owns the tree.
if [ -n "$(git status --porcelain)" ]; then
  say "working tree is dirty. Checkpoint it first:" >&2
  printf '\n  git switch -c crystal/agent-loop\n  git add -A\n  git commit -m "checkpoint: crystal backend before autonomous loop"\n  bash scripts/crystal_agent_gate.sh   # must be green\n\n' >&2
  git status --short >&2
  exit 1
fi

if [ -f .agent-loop/STOP ]; then
  say ".agent-loop/STOP present at startup; nothing to do"
  exit 0
fi

if [ -f .agent-loop/DONE ]; then
  say "DONE marker present; verifying the gate before exiting"
  if bash scripts/crystal_agent_gate.sh; then
    say "goal is met: gate green and .agent-loop/DONE present"
    exit 0
  fi
  say "DONE marker is stale (gate red); removing it and continuing"
  rm -f .agent-loop/DONE
fi

say "agent=$AGENT model=${MODEL:-<session default>} session=$SESSION max_iters=$MAX_ITERS corpus_every=$CORPUS_EVERY jobs=$CORPUS_JOBS"
say "base commit: $(git rev-parse --short HEAD) $(git log -1 --format=%s)"

if [ "$DRY_RUN" = 1 ]; then
  say "dry run: resolved config is valid; no turns executed"
  say "session '$SESSION' will be created on the first turn if it does not exist"
  exit 0
fi

# --- helpers ------------------------------------------------------------------

gate_full() { bash scripts/crystal_agent_gate.sh; }
gate_fast() { bash scripts/crystal_agent_gate.sh --fast; }

count_status() {
  local status="$1" file="$2"
  awk -v s="$status" '$1==s{n++} END{print n+0}' "$file"
}

fixable_count() {
  awk -F'\t' '$3=="fixable"{n++} END{print n+0}' test/crystal_diff_inventory.tsv
}

# is_stalled: true when the last STALL_LIMIT corpus cycles gained nothing.
# Progress is any of: PASS up, fixable down, BUILDFAIL down (a BUILDFAIL that
# became an honest REFUSED is progress for M3).
is_stalled() {
  [ -f "$HISTORY" ] || return 1
  awk -F'\t' -v n="$STALL_LIMIT" '
    NR > 1 { rows[++k] = $0 }
    END {
      if (k < n) exit 1
      s = k - n + 1
      split(rows[s], a, "\t")
      split(rows[k], b, "\t")
      progress = (b[2] > a[2]) || (b[8] < a[8]) || (b[5] < a[5])
      exit progress ? 1 : 0
    }' "$HISTORY"
}

# trailing_regressions: count consecutive corpus-gate failures at the tail.
trailing_regressions() {
  [ -f "$HISTORY" ] || { echo 0; return; }
  awk -F'\t' 'NR>1 { if ($9 != 0) streak++; else streak=0 } END { print streak+0 }' "$HISTORY"
}

run_agent() {
  local i="$1" note="${2:-}" log rc args
  log="$LOGDIR/$(date +%Y%m%d-%H%M%S)-iter$(printf '%03d' "$i").log"

  local prompt
  prompt="Iteration $i of the autonomous Crystal backend loop.

Follow your system prompt and .agent-loop/STATE.md exactly. Pick exactly one
frontier item. If it is uncertain, design and run the cheapest discriminating
experiment first. Implement it, run the full gate
(scripts/crystal_agent_gate.sh), do the bookkeeping, and commit the green step
together with the state update.

Do not ask questions. Do not run the full corpus; the driver runs it every
$CORPUS_EVERY iterations. A targeted subset is fine. Keep tool output small:
targeted grep -n / sed -n ranges, never a whole-file dump or a whole diff; large
outputs have triggered the provider's response block. If .agent-loop/STOP exists,
finish or revert the atomic step, update STATE.md, and end the turn.
${note}"

  args=(run --session "$SESSION" --auto --agent "$AGENT")
  [ -n "$MODEL" ] && args+=(--model "$MODEL")

  say "iteration $i -> $log"
  if command -v timeout >/dev/null 2>&1; then
    timeout "$RUN_TIMEOUT" opencode "${args[@]}" "$prompt" 2>&1 | tee -a "$log"
    rc=${PIPESTATUS[0]}
  else
    opencode "${args[@]}" "$prompt" 2>&1 | tee -a "$log"
    rc=${PIPESTATUS[0]}
  fi
  say "iteration $i: opencode rc=$rc"
  return "$rc"
}

# Newest completed archive the delta runner can use as a cache. Archives written
# before the delta runner existed have no meta.tsv/env.txt, so the first run
# after the upgrade seeds with a full run and every later one is a delta.
previous_corpus_run() {
  local d
  for d in $(ls -dt "$ARCHIVE"/*/ 2>/dev/null); do
    d=${d%/}
    if [ -f "$d/meta.tsv" ] && [ -f "$d/env.txt" ] && [ -f "$d/results.txt" ] && [ -f "$d/COMPLETE" ]; then
      printf '%s\n' "$d"
      return 0
    fi
  done
  return 1
}

archive_corpus() {
  local ts out prev rc grc irc pass diff exitdiff buildfail buildtimeout refused fixable total
  local full_every force_full
  ts=$(date +%Y%m%d-%H%M%S)
  out="$ARCHIVE/$ts"
  mkdir -p "$out"

  full_every="${LOOP_CORPUS_FULL_EVERY:-20}"
  force_full="${LOOP_CORPUS_FULL:-0}"
  corpus_runs=$((${corpus_runs:-0} + 1))
  prev=$(previous_corpus_run) || prev=""

  # A full run is the only source a baseline may be re-baselined from, and the
  # backstop for a cache-key gap. Delta runs reuse the previous verdict for
  # programs whose emitted .cr and test source did not change.
  if [ "$force_full" = 1 ] || [ -z "$prev" ] \
     || { [ "$full_every" -gt 0 ] && [ $((corpus_runs % full_every)) -eq 0 ]; }; then
    say "corpus run $corpus_runs: full -> $out (jobs=$CORPUS_JOBS)"
    bash scripts/crystal_corpus_delta.sh --full "$out" "$CORPUS_JOBS" 2>&1 | tee "$out.log"
  else
    say "corpus run $corpus_runs: delta from ${prev##*/} -> $out (jobs=$CORPUS_JOBS)"
    bash scripts/crystal_corpus_delta.sh --prev "$prev" "$out" "$CORPUS_JOBS" 2>&1 | tee "$out.log"
  fi
  rc=${PIPESTATUS[0]}

  if [ "$rc" -ne 0 ] || [ ! -f "$out/results.txt" ]; then
    say "corpus run failed (rc=$rc); see $out.log"
    tail -n 20 "$out.log" >&2
    return 1
  fi

  bash scripts/crystal_corpus_gate.sh "$out/results.txt" > "$out/corpus-gate.txt" 2>&1
  grc=$?
  bash scripts/crystal_diff_inventory.sh "$out/results.txt" > "$out/inventory-check.txt" 2>&1
  irc=$?

  pass=$(count_status PASS "$out/results.txt")
  diff=$(count_status DIFF "$out/results.txt")
  exitdiff=$(count_status EXITDIFF "$out/results.txt")
  buildfail=$(count_status BUILDFAIL "$out/results.txt")
  buildtimeout=$(count_status BUILDTIMEOUT "$out/results.txt")
  refused=$(count_status REFUSED "$out/results.txt")
  fixable=$(fixable_count)
  total=$(wc -l < "$out/results.txt" | tr -d ' ')

  printf '%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\n' \
    "$ts" "$pass" "$diff" "$exitdiff" "$buildfail" "$buildtimeout" \
    "$refused" "$fixable" "$grc" "$irc" >> "$HISTORY"

  say "corpus: PASS $pass / $total, DIFF $diff, BUILDFAIL $buildfail, REFUSED $refused, fixable $fixable"
  say "corpus gate rc=$grc, inventory rc=$irc -> $out"
  [ "$grc" -eq 0 ] || say "REGRESSION: a baselined PASS stopped passing; see $out/corpus-gate.txt"

  return 0
}

# --- main loop ----------------------------------------------------------------

note=""
fail_streak=0
for ((i = 1; i <= MAX_ITERS; i++)); do
  if [ -f .agent-loop/STOP ]; then
    say ".agent-loop/STOP present; stopping before iteration $i"
    exit 0
  fi

  if [ "$MAX_SECONDS" -gt 0 ]; then
    elapsed=$(( $(date +%s) - START ))
    if [ "$elapsed" -ge "$MAX_SECONDS" ]; then
      say "wall-clock cap reached after ${elapsed}s; stopping before iteration $i"
      exit 2
    fi
  fi

  if run_agent "$i" "$note"; then
    fail_streak=0
  else
    rc=$?
    fail_streak=$((fail_streak + 1))
    say "turn failed (rc=$rc); consecutive failed turns: $fail_streak/$FAIL_LIMIT"
    if [ "$fail_streak" -ge "$FAIL_LIMIT" ]; then
      say "stopping after $fail_streak consecutive failed turns. Last output:"
      last_log=$(ls -t "$LOGDIR"/*-iter*.log 2>/dev/null | head -1)
      [ -n "$last_log" ] && tail -n 20 "$last_log" >&2
      exit 5
    fi
    note="The previous turn failed before doing any work (opencode rc=$rc).
Retry the same item. If the failure names a provider or model problem, do not
retry the identical call; report it and end the turn."
    continue
  fi
  note=""

  if [ -f .agent-loop/DONE ]; then
    say "DONE marker found; verifying the gate independently"
    if gate_full; then
      say "goal met after iteration $i"
      exit 0
    fi
    say "DONE marker rejected: gate is red; removing it and continuing"
    rm -f .agent-loop/DONE
    note="You wrote .agent-loop/DONE, but the gate is red. Fix the gate first;
do not claim the goal is met."
  fi

  # Independent re-run of the cheap gate. The agent has had its turn; this is
  # the driver's own check that the turn left the tree green.
  if ! gate_fast > "$LOGDIR/gate-$(printf '%03d' "$i").log" 2>&1; then
    say "fast gate is red after iteration $i; see $LOGDIR/gate-$(printf '%03d' "$i").log"
    note="The fast gate is red after your turn (see $LOGDIR/gate-$(printf '%03d' "$i").log).
Repair it before starting any new item."
  else
    say "fast gate green after iteration $i"
  fi

  if (( i % CORPUS_EVERY == 0 )); then
    if archive_corpus; then
      if [ "$(tail -1 "$HISTORY" | cut -f9)" != "0" ]; then
        note="The last full-corpus run REGRESSED a baselined PASS. See the newest
corpus-gate.txt under .agent-loop/corpus/. Restore the baseline before any new
feature work."
      fi

      if [ "$(trailing_regressions)" -ge 2 ]; then
        say "two consecutive corpus regressions; stopping for a human decision"
        exit 4
      fi

      if is_stalled; then
        say "no milestone movement in the last $STALL_LIMIT corpus runs; stopping"
        say "last rows:"
        tail -n "$STALL_LIMIT" "$HISTORY" >&2
        exit 3
      fi
    else
      say "corpus run failed to produce results; continuing (the next cycle will retry)"
    fi
  fi
done

say "iteration cap ($MAX_ITERS) reached"
exit 2
