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
#   LOOP_CORPUS_EVERY   extra turn-count corpus trigger; 0 = off (default: 0).
#                       The real trigger is the MEASUREMENT, not the turn count:
#                       a relaunch resets `i`, so a turn counter can mean no
#                       corpus run (and no legal adoption) for days.
#   LOOP_CORPUS_MAX_AGE_H    measure when the newest run is this old (default: 20)
#   LOOP_CORPUS_MAX_COMMITS  ...or when this many emitter commits landed since
#                       the HEAD that run recorded in provenance.tsv (default: 10)
#   LOOP_CORPUS_FULL    force a full (non-delta) corpus run (default: 0)
#   LOOP_CORPUS_FULL_EVERY  full run every N corpus cycles, 0 = off (default: 0)
#   LOOP_CORPUS_FULL_MAX_AGE_H  full run when the newest kind=full run is this
#                       old (default: 168 = one week); this is the cache backstop
#                       that makes delta adoption safe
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
# Adoption debt: a green corpus run with a clean inventory writes
# .agent-loop/ADOPT (gitignored) naming its directory. While that file exists
# the HANDOFF says ADOPTION TURN and the next turn re-baselines; it is removed
# only when test/crystal_corpus_baseline.txt matches that run row for row, so a
# forgotten adoption survives a fresh transcript and a driver restart.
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
# Corpus cadence is driven by the MEASUREMENT, not by the turn counter: a turn
# counter restarts at 1 on every relaunch, so five relaunches in a day can mean
# no corpus run at all (and therefore no legal adoption). LOOP_CORPUS_EVERY is
# kept as an optional extra trigger; 0 means "age/commit driven only".
CORPUS_EVERY="${LOOP_CORPUS_EVERY:-0}"
CORPUS_MAX_AGE_H="${LOOP_CORPUS_MAX_AGE_H:-20}"
CORPUS_MAX_COMMITS="${LOOP_CORPUS_MAX_COMMITS:-10}"
CORPUS_FULL_MAX_AGE_H="${LOOP_CORPUS_FULL_MAX_AGE_H:-168}"
ADOPT=".agent-loop/ADOPT"
LAST_CORPUS_DIR=""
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

# --- corpus archive helpers -----------------------------------------------
# Defined before handoff(): the dry run and every HANDOFF block ask these
# questions, and a function must exist before it is CALLED, not before it
# is defined.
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

run_field() {  # $1 = run dir, $2 = provenance key
  [ -f "$1/provenance.tsv" ] || return 1
  sed -n "s/^$2=//p" "$1/provenance.tsv" | head -1
}

run_age_h() {  # hours since the run's own timestamp (its directory name)
  local ts epoch
  ts="${1%/}"; ts="${ts##*/}"
  epoch=$(date -d "$(printf '%s' "$ts" | sed 's/^\(....\)\(..\)\(..\)-\(..\)\(..\)\(..\)$/\1-\2-\3 \4:\5:\6/')" +%s 2>/dev/null) || return 1
  echo $(( ($(date +%s) - epoch) / 3600 ))
}

emitter_commits_since() {  # $1 = sha the run measured at
  git log --oneline "$1..HEAD" -- src lib 2>/dev/null | awk 'END{print NR+0}'
}

newest_kind_run() {  # $1 = full|delta ; newest completed run whose provenance says so
  local d k
  for d in $(ls -dt "$ARCHIVE"/*/ 2>/dev/null); do
    d=${d%/}
    [ -f "$d/COMPLETE" ] && [ -f "$d/results.txt" ] || continue
    k=$(run_field "$d" kind) || continue
    [ "$k" = "$1" ] && { printf '%s\n' "$d"; return 0; }
  done
  return 1
}

# corpus_due: should this iteration end with a measurement?
# The trigger is the measurement's AGE or the amount of EMITTER WORK since it,
# both read from disk, so it survives a driver relaunch. LOOP_CORPUS_EVERY, if
# set, is an additional turn-count trigger.
corpus_due() {
  local prev age head
  prev=$(previous_corpus_run) || return 0   # nothing measured yet
  age=$(run_age_h "$prev" 2>/dev/null) || age=""
  head=$(run_field "$prev" head 2>/dev/null) || head=""
  if [ -n "$age" ] && [ "$age" -ge "$CORPUS_MAX_AGE_H" ]; then return 0; fi
  if [ -n "$head" ] && [ "$head" != "-" ] && \
     [ "$(emitter_commits_since "$head")" -ge "$CORPUS_MAX_COMMITS" ]; then
    return 0
  fi
  return 1
}

# The adoption debt is a FILE, not a memory: a green run with a clean inventory
# that nobody re-baselined leaves .agent-loop/ADOPT naming its directory, and
# the handoff leads with it until the baseline matches that run exactly.
adopted_run() {
  local d
  [ -f "$ADOPT" ] || return 1
  d=$(head -1 "$ADOPT")
  [ -n "$d" ] && [ -f "$d/results.txt" ] || return 1
  [ -z "$(diff <(sort "$d/results.txt") <(sort test/crystal_corpus_baseline.txt) 2>/dev/null)" ] || return 1
  printf '%s\n' "$d"
}

adopt_note() {
  local d
  adopted_run >/dev/null && { rm -f "$ADOPT"; return 0; }
  [ -f "$ADOPT" ] || return 0
  d=$(head -1 "$ADOPT")
  if ! bash scripts/crystal_diff_inventory.sh "$d/results.txt" >/dev/null 2>&1; then
    printf 'ADOPTION BLOCKED. Corpus run %s has DIFF program(s) with no inventory
row, so it cannot be adopted yet. Add ONE row per program to
test/crystal_diff_inventory.tsv with a MEASURED disposition (cause from
%s/logs, not a guess), then re-baseline IN PLACE from %s/results.txt, commit,
and remove %s. Do not start a new feature item first.\n' \
      "${d##*/}" "$d" "$d" "$ADOPT"
    return 0
  fi
  printf 'ADOPTION TURN. Corpus run %s is green with a clean inventory, but
test/crystal_corpus_baseline.txt still carries an older run. Re-baseline it IN
PLACE from %s/results.txt (same keys, same order, statuses from that file), add
the phase entry, commit, and remove %s -- then end the turn. Do not start a new
feature item until the baseline names %s.\n' "$d" "$d" "$ADOPT" "${d##*/}"
}

bookkeeping_line() {
  local prev age head commits inv
  if ! prev=$(previous_corpus_run); then
    printf 'no corpus run on disk'
  else
    age=$(run_age_h "$prev" 2>/dev/null) || age="?"
    head=$(run_field "$prev" head 2>/dev/null) || head=""
    if [ -n "$head" ] && [ "$head" != "-" ]; then
      commits=$(emitter_commits_since "$head")
    else
      commits="?"
    fi
    # Ask the inventory about the run ITSELF, not about the history row: the row
    # is a snapshot from the moment the run finished, and a row added later
    # (or a baseline adopted later) changes the answer.
    if bash scripts/crystal_diff_inventory.sh "$prev/results.txt" >/dev/null 2>&1; then
      inv="clean"
    else
      inv="UNCLASSIFIED DIFF(s)"
    fi
    printf 'measured @ %s (%sh ago, %s), %s emitter commit(s) since, inventory %s' \
      "${prev##*/}" "$age" "$(run_field "$prev" kind 2>/dev/null || echo legacy)" \
      "$commits" "$inv"
  fi
  if [ -f "$ADOPT" ]; then
    printf ', ADOPTION OWED (%s)' "$(head -1 "$ADOPT")"
  fi
}

last_corpus_summary() {
  if [ ! -f "$HISTORY" ] || [ "$(wc -l < "$HISTORY")" -le 1 ]; then
    printf 'none yet this driver run'
    return
  fi
  tail -n 1 "$HISTORY" | awk -F'\t' '{
    printf "%s: PASS %s, DIFF %s, BUILDFAIL %s, REFUSED %s, fixable %s; recorded gate rc %s, recorded inventory rc %s",
           $1, $2, $3, $5, $7, $8, $9, $10 }'
}

handoff() {  # $1 = iteration number; the driver-owned part of the prompt
  local i="$1" st head next_block dirty_n
  st="$(tree_dirty)"
  head="$(git log --oneline -1 2>/dev/null || echo none)"
  next_block="$(next_item)"
  [ -n "$next_block" ] || next_block="MISSING -- add a '## NEXT' block to STATE.md (one item, a few lines)"
  # The prompt is passed as ONE argv entry, and Linux caps a single entry at
  # MAX_ARG_STRLEN (32 pages = 128 KiB). A `## NEXT` block that accumulates its
  # superseded paragraphs in place passed that cap and killed three turns with
  # "Argument list too long" before the model was ever reached. The live part is
  # the block's TOP, so cap the inline copy and name the real fix: an oversized
  # block is a bookkeeping bug, not a reason to stop the loop.
  if [ "$(printf '%s' "$next_block" | wc -c | tr -d ' ')" -gt 65536 ]; then
    next_block="$(printf '%s\n' "$next_block" | head -c 65536 | sed '$d')
[TRUNCATED at 64 KiB by the driver: STATE.md's '## NEXT' block is oversized. The
live part is above; move the superseded Status/NEXT-ITEM paragraphs to
.agent-loop/state-archive.md (see the block's own note) before the next turn.]"
  fi

  printf 'HANDOFF (driver, iteration %s)\n' "$i"
  if [ -z "$st" ]; then
    printf 'tree: clean\n'
  else
    dirty_n=$(printf '%s\n' "$st" | wc -l | tr -d ' ')
    printf 'tree: DIRTY (%s paths)\n' "$dirty_n"
    printf 'dirty: %s\n' "$(printf '%s\n' "$st" | head -8 | sed 's/^ *//' | tr '\n' ';' | sed 's/;/; /g')"
  fi
  printf 'head: %s\n' "$head"
  printf 'bookkeeping: %s\n' "$(bookkeeping_line)"
  if [ -f "$ADOPT" ]; then
    printf 'adopt: %s is measured and NOT yet adopted -- this is an ADOPTION TURN first (details: %s)\n' \
      "$(head -1 "$ADOPT")" "$ADOPT"
  fi
  printf 'next:\n%s\n' "$next_block"
  printf 'gate: %s\n' "${LAST_GATE:-not run yet this driver run}"
  printf 'corpus: %s\n' "$(last_corpus_summary)"
  printf 'reads: %s -- targeted sed/grep only, never a whole-file dump\n' "$(state_reads)"
}

# The loop commits every green step. A dirty base would blur what an iteration
# changed, and the first bail-out would be indistinguishable from pre-existing
# work. One checkpoint, then the loop owns the tree.
say "agent=$AGENT model=${MODEL:-<session default>} session=${SESSION_PIN:-fresh per iteration (stamp $SESSION_STAMP)} max_iters=$MAX_ITERS corpus_age=${CORPUS_MAX_AGE_H}h corpus_commits=$CORPUS_MAX_COMMITS full_age=${CORPUS_FULL_MAX_AGE_H}h jobs=$CORPUS_JOBS"
say "base commit: $(git rev-parse --short HEAD) $(git log -1 --format=%s)"

# The bookkeeping ledger's own verdict, printed before any work: a stale
# baseline or an unclassified DIFF is a debt the first turn must see.
if check_out=$(bash scripts/crystal_status.sh --check 2>&1); then
  say "bookkeeping check: PASS"
else
  say "bookkeeping check: FAIL -- adopt/measure before a new feature item"
  printf '%s\n' "$check_out" | sed -n 's/^  FAIL  /    /p'
fi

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
  say "handoff block for iteration 1 ($(handoff 1 | wc -c | tr -d ' ') bytes; argv entry cap 131072):"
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

Do not ask questions. Do not run the full corpus; the driver measures it when the
newest run is older than ${CORPUS_MAX_AGE_H}h or ${CORPUS_MAX_COMMITS} emitter
commits have landed since it (and forces a FULL run at least every
${CORPUS_FULL_MAX_AGE_H}h). A targeted subset is fine. Keep tool output small:
targeted grep -n / sed -n ranges, never a whole-file dump or a whole diff; large
outputs have triggered the provider's response block. If .agent-loop/STOP exists,
finish or revert the atomic step, update STATE.md, and end the turn.
${note}"

  args=(run --session "$session" --auto --agent "$AGENT" --title "crystalizer i$i $tag")
  [ -n "$MODEL" ] && args+=(--model "$MODEL")

  say "iteration $i ($tag, session $session, prompt $(printf '%s' "$prompt" | wc -c | tr -d ' ') bytes) -> $log"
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


archive_corpus() {
  local ts out prev rc grc irc pass diff exitdiff buildfail buildtimeout refused fixable total
  local full_every force_full full_due last_full fage
  ts=$(date +%Y%m%d-%H%M%S)
  out="$ARCHIVE/$ts"
  mkdir -p "$out"
  LAST_CORPUS_DIR="$out"

  full_every="${LOOP_CORPUS_FULL_EVERY:-0}"
  force_full="${LOOP_CORPUS_FULL:-0}"
  corpus_runs=$((${corpus_runs:-0} + 1))
  prev=$(previous_corpus_run) || prev=""

  # A full run is the mandatory backstop for the delta cache key: it rebuilds
  # every program against the current toolchain, so no stale entry survives it.
  # Its trigger is the AGE of the newest provenance-recorded full run (default
  # one week), not a turn counter, so a relaunch cannot postpone it forever.
  # Adoption itself is allowed from a delta run: env.txt is part of the cache
  # key, so a reused verdict was measured by the same toolchain, and every
  # program whose emitted .cr or test source changed was rebuilt.
  full_due=0
  if [ "$force_full" = 1 ] || [ -z "$prev" ]; then
    full_due=1
  elif [ "$full_every" -gt 0 ] && [ $((corpus_runs % full_every)) -eq 0 ]; then
    full_due=1
  else
    last_full=$(newest_kind_run full) || last_full=""
    if [ -z "$last_full" ]; then
      full_due=1
    else
      fage=$(run_age_h "$last_full" 2>/dev/null) || fage=""
      if [ -n "$fage" ] && [ "$fage" -ge "$CORPUS_FULL_MAX_AGE_H" ]; then
        full_due=1
      fi
    fi
  fi
  if [ "$full_due" = 1 ]; then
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

  # Adoption debt outranks a new feature item: it is a file on disk, so it
  # survives a fresh transcript, a driver restart and an ignored turn.
  adopt_line="$(adopt_note)"
  if [ -n "$adopt_line" ]; then
    note="$adopt_line
$note"
  fi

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

  # Measure when the ledger is old or a lot of emitter work has landed since it
  # (LOOP_CORPUS_EVERY adds an optional turn-count trigger). Both are read from
  # disk, so a relaunch cannot reset them the way `i % N` did.
  corpus_now=0
  corpus_due && corpus_now=1
  if [ "$CORPUS_EVERY" -gt 0 ] && (( i % CORPUS_EVERY == 0 )); then
    corpus_now=1
  fi
  if [ "$corpus_now" = 1 ]; then
    if archive_corpus; then
      grc_tail=$(tail -1 "$HISTORY" | cut -f9)
      irc_tail=$(tail -1 "$HISTORY" | cut -f10)
      if [ "$grc_tail" != "0" ]; then
        rm -f "$ADOPT"
        note="${note}The last full-corpus run REGRESSED a baselined PASS. See the
newest corpus-gate.txt under .agent-loop/corpus/. Restore the baseline before
any new feature work."
        REUSE_SESSION="$session"
      elif [ "$irc_tail" != "0" ]; then
        # Green but not adoptable: an unclassified DIFF is a bookkeeping debt,
        # and for six runs in a row it was recorded and then ignored.
        printf '%s\n' "$LAST_CORPUS_DIR" > "$ADOPT"
        note="${note}The newest corpus run (${LAST_CORPUS_DIR##*/}) has DIFF
program(s) with no inventory row. Add ONE row per program to
test/crystal_diff_inventory.tsv with a MEASURED disposition (cause from
$LAST_CORPUS_DIR/logs, not a guess), then re-baseline from that run. Do not
start a new feature item first; see $LAST_CORPUS_DIR/inventory-check.txt."
        REUSE_SESSION="$session"
      else
        # Green and clean: the baseline is now behind a real measurement.
        # Adoption is an item of its own, recorded on disk so it cannot be lost
        # to a fresh transcript or a driver restart.
        printf '%s\n' "$LAST_CORPUS_DIR" > "$ADOPT"
        note="${note}The newest corpus run (${LAST_CORPUS_DIR##*/}) is green with
a clean inventory and has NOT been adopted. Re-baseline
test/crystal_corpus_baseline.txt IN PLACE from $LAST_CORPUS_DIR/results.txt,
commit that with the phase entry, and remove .agent-loop/ADOPT."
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
