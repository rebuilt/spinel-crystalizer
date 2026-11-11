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
# Context: every iteration starts in a NEW opencode session, so no turn inherits
# the previous transcript. The driver hands the turn a small HANDOFF block (tree
# state, HEAD, the STATE.md `## NEXT` item, the last gate/corpus result, and the
# file ranges worth reading); STATE.md is the durable handoff. A turn that fails,
# leaves the fast gate red, or leaves a red corpus keeps its session for the
# retry. A dirty tree gets exactly one reconciliation turn before the loop
# refuses to start new work.
#
# Environment:
#   LOOP_AGENT          agent id                  (default: crystalizer)
#   LOOP_SESSION        pin every turn to one session id (default: a fresh
#                       ses_crystalizerloop_<timestamp>_i<NNN> per iteration)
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
#   LOOP_ALLOW_DIRTY    let a turn start on a dirty tree (default: 0)
#
# Stop: `touch .agent-loop/STOP` (checked between turns, and by the agent each
# turn). The driver never deletes that file.
#
# Exit codes: 0 goal met or STOP; 2 iteration/wall-clock cap; 3 stalled;
#             4 repeated corpus regressions; 5 repeated failed turns;
#             6 tree still dirty after one reconciliation turn; 1 setup error.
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
# A fresh session per ITERATION, not per driver run. A long-lived transcript
# accumulates every turn's tool output and the provider eventually rejects it
# ("Provider blocked the response"). STATE.md's `## NEXT` block is the durable
# handoff, so rotating the transcript costs nothing. Set LOOP_SESSION to pin one
# specific session (resume a transcript) for every turn instead.
SESSION_PIN="${LOOP_SESSION:-}"
SESSION_STAMP="$(date +%Y%m%d_%H%M%S)"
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
ALLOW_DIRTY="${LOOP_ALLOW_DIRTY:-0}"

LOGDIR=".agent-loop/logs"
ARCHIVE=".agent-loop/corpus"
HISTORY="$ARCHIVE/history.tsv"
START=$(date +%s)
LAST_GATE=""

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

# --- handoff helpers ----------------------------------------------------------
#
# The driver, not the model, decides what a turn reads. A fresh session gets a
# small HANDOFF block naming the one frontier item and the exact file ranges
# worth opening; STATE.md and GOAL.md are archives and are never dumped whole.

# The one item a turn works, from STATE.md's canonical `## NEXT` block. The
# block is a few lines; the driver passes all of it and hashes all of it.
next_item() {
  awk '
    /^## NEXT[[:space:]]*$/ { inq = 1; next }
    inq && /^## / { exit }
    inq && !started && !NF { next }
    inq { started = 1; print }
  ' .agent-loop/STATE.md 2>/dev/null
}

next_hash() { next_item | cksum; }

session_for() {  # $1 = iteration number; empty LOOP_SESSION means fresh per turn
  if [ -n "$SESSION_PIN" ]; then
    printf '%s' "$SESSION_PIN"
  else
    printf 'ses_crystalizerloop_%s_i%03d' "$SESSION_STAMP" "$1"
  fi
}

tree_dirty() { git status --porcelain --untracked-files=all 2>/dev/null; }

# Line ranges worth reading, so a fresh session never opens a 16k-line file.
state_reads() {
  local top nstart nend goal_top goal_open blk
  nstart=$(grep -n '^## NEXT[[:space:]]*$' .agent-loop/STATE.md 2>/dev/null | head -1 | cut -d: -f1)
  top=$(( ${nstart:-1} - 1 ))
  [ "$top" -lt 1 ] && top=1
  if [ -n "$nstart" ]; then
    nend=$(awk -v s="$nstart" 'NR > s && /^## / { print NR - 1; exit }' .agent-loop/STATE.md 2>/dev/null)
    [ -n "$nend" ] || nend=$nstart
  fi
  goal_top=$(grep -n '^## Milestones' .agent-loop/GOAL.md 2>/dev/null | head -1 | cut -d: -f1)
  goal_open=$(grep -n '^- \[ \]' .agent-loop/GOAL.md 2>/dev/null | head -1 | cut -d: -f1)
  blk=$(grep -n '^## Watch list' .agent-loop/BLOCKERS.md 2>/dev/null | head -1 | cut -d: -f1)

  printf 'STATE.md:1-%s and %s-%s' "$top" "${nstart:-$top}" "${nend:-$top}"
  [ -n "$goal_top" ] && printf ' | GOAL.md:1-%s' "$goal_top"
  [ -n "$goal_open" ] && printf ' and %s' "$goal_open"
  if [ -n "$blk" ]; then
    printf ' | BLOCKERS.md:1-60 and %s' "$blk"
  else
    printf ' | BLOCKERS.md by test name (grep -n), never whole rows'
  fi
}

last_corpus_summary() {
  if [ ! -f "$HISTORY" ] || [ "$(wc -l < "$HISTORY")" -le 1 ]; then
    printf 'none yet this driver run'
    return
  fi
  tail -n 1 "$HISTORY" | awk -F'\t' '{
    printf "%s: PASS %s, DIFF %s, BUILDFAIL %s, REFUSED %s, fixable %s, corpus-gate rc %s, inventory rc %s",
           $1, $2, $3, $5, $7, $8, $9, $10 }'
}

handoff() {  # $1 = iteration number; the driver-owned part of the prompt
  local i="$1" st head next_block dirty_n
  st="$(tree_dirty)"
  head="$(git log --oneline -1 2>/dev/null || echo none)"
  next_block="$(next_item)"
  [ -n "$next_block" ] || next_block="MISSING -- add a '## NEXT' block to STATE.md (one item, a few lines)"

  printf 'HANDOFF (driver, iteration %s)\n' "$i"
  if [ -z "$st" ]; then
    printf 'tree: clean\n'
  else
    dirty_n=$(printf '%s\n' "$st" | wc -l | tr -d ' ')
    printf 'tree: DIRTY (%s paths)\n' "$dirty_n"
    printf 'dirty: %s\n' "$(printf '%s\n' "$st" | head -8 | sed 's/^ *//' | tr '\n' ';' | sed 's/;/; /g')"
  fi
  printf 'head: %s\n' "$head"
  printf 'next:\n%s\n' "$next_block"
  printf 'gate: %s\n' "${LAST_GATE:-not run yet this driver run}"
  printf 'corpus: %s\n' "$(last_corpus_summary)"
  printf 'reads: %s -- targeted sed/grep only, never a whole-file dump\n' "$(state_reads)"
}

# The loop commits every green step. A dirty base would blur what an iteration
# changed, and the first bail-out would be indistinguishable from pre-existing
# work. One checkpoint, then the loop owns the tree.
say "agent=$AGENT model=${MODEL:-<session default>} session=${SESSION_PIN:-fresh per iteration (stamp $SESSION_STAMP)} max_iters=$MAX_ITERS corpus_every=$CORPUS_EVERY jobs=$CORPUS_JOBS"
say "base commit: $(git rev-parse --short HEAD) $(git log -1 --format=%s)"

# --dry-run is read-only: it prints the resolved config and the first handoff
# even on a dirty tree or with a STOP marker in place.
if [ "$DRY_RUN" = 1 ]; then
  say "dry run: resolved config is valid; no turns executed"
  if [ -n "$SESSION_PIN" ]; then
    say "session pinned to '$SESSION_PIN'"
  else
    say "a fresh session '$(session_for 1)' will be created for each iteration"
  fi
  if [ -n "$(tree_dirty)" ]; then
    say "tree is DIRTY; iteration 1 would be a reconciliation turn:"
    tree_dirty | sed 's/^/  /'
  else
    say "tree is clean"
  fi
  say "handoff block for iteration 1:"
  handoff 1 | sed 's/^/  /'
  exit 0
fi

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
  local i="$1" note="${2:-}" session="$3" tag="${4:-iter}" log rc args prompt
  log="$LOGDIR/$(date +%Y%m%d-%H%M%S)-${tag}$(printf '%03d' "$i").log"

  prompt="Iteration $i of the autonomous Crystal backend loop.

$(handoff "$i")

Follow your system prompt and the 'next' item above exactly -- one item per
turn, never a second. Open only the file ranges the HANDOFF names: STATE.md,
GOAL.md and BLOCKERS.md are archives. If the item is uncertain, design and run
the cheapest discriminating experiment first and record it in
.agent-loop/experiments/ before implementing. Then implement it, run the full
gate (scripts/crystal_agent_gate.sh), do the bookkeeping, and commit the green
step together with the state update; in that same commit advance STATE.md's
\`## NEXT\` block to the following item.

Do not ask questions. Do not run the full corpus; the driver runs it every
$CORPUS_EVERY iterations. A targeted subset is fine. Keep tool output small:
targeted grep -n / sed -n ranges, never a whole-file dump or a whole diff; large
outputs have triggered the provider's response block. If .agent-loop/STOP exists,
finish or revert the atomic step, update STATE.md, and end the turn.
${note}"

  args=(run --session "$session" --auto --agent "$AGENT" --title "crystalizer i$i $tag")
  [ -n "$MODEL" ] && args+=(--model "$MODEL")

  say "iteration $i ($tag, session $session) -> $log"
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
REUSE_SESSION=""
dirty_turn_done=0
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

  # One reconciliation turn for a dirty tree, then refuse: a wedged tree must
  # not leak into every later turn's handoff.
  dirty="$(tree_dirty)"
  if [ -n "$dirty" ] && [ "$ALLOW_DIRTY" != 1 ]; then
    if [ "$dirty_turn_done" != 0 ]; then
      say "tree is still dirty after one reconciliation turn; refusing to start iteration $i"
      printf '%s\n' "$dirty" >&2
      exit 6
    fi
    dirty_turn_done=1
    rsession="${REUSE_SESSION:-$(session_for "$i")-reconcile}"
    say "tree is dirty before iteration $i; one reconciliation turn on $rsession"
    run_agent "$i" "RECONCILIATION TURN. Do not start a new item. The working tree is dirty
before this turn:

$dirty

Commit it (with the gate green) or revert it. Then end the turn; the driver
starts the next item in a fresh turn." "$rsession" "reconcile"
    dirty="$(tree_dirty)"
    if [ -n "$dirty" ]; then
      say "tree is still dirty after the reconciliation turn; refusing to start iteration $i"
      printf '%s\n' "$dirty" >&2
      exit 6
    fi
    say "tree is clean again; starting iteration $i"
    note=""
    REUSE_SESSION=""
  else
    dirty_turn_done=0
    if [ -n "$dirty" ]; then
      say "tree is dirty before iteration $i; LOOP_ALLOW_DIRTY=1, the turn must reconcile it"
      note="The working tree is dirty before this turn. Commit or revert this work
first, then start the NEXT item:
$dirty"
    fi
  fi

  session="$(session_for "$i")"
  [ -n "$REUSE_SESSION" ] && session="$REUSE_SESSION"
  head_before="$(git rev-parse HEAD 2>/dev/null)"
  next_before="$(next_hash)"

  if run_agent "$i" "$note" "$session" "iter"; then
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
    # A killed turn can leave a wedged transcript; every other failure keeps the
    # session so the retry has the reasoning that failed.
    if [ "$rc" = 124 ]; then
      REUSE_SESSION=""
      note="The previous turn timed out (opencode rc=124) and its session was
discarded. Retry the same item in a fresh session, in smaller steps."
    else
      REUSE_SESSION="$session"
      note="The previous turn failed before doing any work (opencode rc=$rc).
Retry the same item in this session. If the failure names a provider or model
problem, do not retry the identical call; report it and end the turn."
    fi
    continue
  fi
  note=""
  REUSE_SESSION=""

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
    REUSE_SESSION="$session"
  fi

  # Independent re-run of the cheap gate. The agent has had its turn; this is
  # the driver's own check that the turn left the tree green.
  if ! gate_fast > "$LOGDIR/gate-$(printf '%03d' "$i").log" 2>&1; then
    say "fast gate is red after iteration $i; see $LOGDIR/gate-$(printf '%03d' "$i").log"
    LAST_GATE="RED after iteration $i (log: $LOGDIR/gate-$(printf '%03d' "$i").log)"
    note="The fast gate is red after your turn (see $LOGDIR/gate-$(printf '%03d' "$i").log).
Repair it before starting any new item."
    REUSE_SESSION="$session"
  else
    say "fast gate green after iteration $i"
    LAST_GATE="fast gate ok after iteration $i"
  fi

  # A commit that leaves ## NEXT pointing at the finished item makes the next
  # turn redo the work.
  head_after="$(git rev-parse HEAD 2>/dev/null)"
  if [ "$head_before" != "$head_after" ] && [ "$(next_hash)" = "$next_before" ]; then
    say "iteration $i committed but did not advance STATE.md ## NEXT"
    note="${note}You committed but left STATE.md's ## NEXT pointing at the item you
just finished. Update ## NEXT to the following item (same commit if possible)
before starting new work."
    REUSE_SESSION="$session"
  fi

  if (( i % CORPUS_EVERY == 0 )); then
    if archive_corpus; then
      if [ "$(tail -1 "$HISTORY" | cut -f9)" != "0" ]; then
        note="${note}The last full-corpus run REGRESSED a baselined PASS. See the
newest corpus-gate.txt under .agent-loop/corpus/. Restore the baseline before
any new feature work."
        REUSE_SESSION="$session"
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
