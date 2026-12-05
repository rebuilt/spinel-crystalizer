#!/usr/bin/env bash
# Crystal backend status ledger.
#
# Answers "how many tests pass?" with provenance, because the answer has two
# honest forms and they are not the same number:
#
#   measured   test/crystal_corpus_baseline.txt carries the verdicts of the
#              newest ADOPTED corpus run -- the file crystal_corpus_gate.sh
#              enforces. Every row was produced by an actual build against CRuby.
#
#   claimed    .agent-loop/STATE.md also reports "N expected at HEAD": the
#              adopted floor plus the single-program gains landed after that
#              run. That number is hand-written prose in a handoff file. Nothing
#              recomputes it, so this tool prints it separately, labelled, and
#              never adds it into the measured count.
#
# This tool is read-only. It never writes the repo, and never writes under
# .agent-loop/ -- the autonomous loop is the sole writer there.
#
# Design and the Tier B (`--verify`) plan: docs/internals/crystal-status.md
#
# Usage:
#   crystal_status.sh [--json] [--check] [--baseline FILE]
#
#   --json            machine-readable ledger on stdout
#   --check           validate the bookkeeping (baseline shape, corpus
#                     membership, DIFF inventory) and exit 3 on any defect.
#                     Since a stale baseline passes every shape check, --check
#                     also asserts FRESHNESS: the newest run's age, the number
#                     of emitter commits since it, the newest run's own DIFF
#                     inventory, and that STATE.md's claim line parses.
#                     It also reports, informationally, whether a driver is
#                     writing THIS checkout (a stopped loop is legitimate and
#                     never changes the exit status).
#   --baseline FILE   verdict ledger to report (default:
#                     test/crystal_corpus_baseline.txt)
#
# Environment:
#   CRYSTAL_STATUS_TREND   how many corpus runs to show in the trend (default 6)
#   CRYSTAL_STATUS_STATE   the handoff whose "at HEAD" claim is read (default
#                          .agent-loop/STATE.md; set it to test other phrasings)
#   CRYSTAL_STATUS_MAX_AGE_H       --check age limit, hours (default 24)
#   CRYSTAL_STATUS_MAX_COMMITS     --check emitter-commit limit since the run
#                                  (default 10)
#   CRYSTAL_STATUS_FULL_MAX_AGE_H  --check age limit for the newest FULL run,
#                                  hours (default 168, one week)
#
# Exit codes: 0 the ledger printed (whatever it says); 2 usage/harness error;
#             3 --check found a defect. Verdict counts never determine the exit
#             code -- the same rule scripts/crystal_corpus_delta.sh follows.
set -u
cd "$(git rev-parse --show-toplevel)" || exit 1
REPO=$PWD

BASE=test/crystal_corpus_baseline.txt
INVENTORY=test/crystal_diff_inventory.tsv
ARCHIVE=.agent-loop/corpus
STATE=${CRYSTAL_STATUS_STATE:-.agent-loop/STATE.md}
TREND=${CRYSTAL_STATUS_TREND:-6}
JSON=0
CHECK=0

usage() { awk 'NR>1 { if (/^#/) print; else exit }' "$0"; }
die()   { echo "crystal-status: $*" >&2; exit 2; }

while [ $# -gt 0 ]; do
  case "$1" in
    -h|--help) usage; exit 0 ;;
    --json) JSON=1 ;;
    --check) CHECK=1 ;;
    --baseline) [ $# -ge 2 ] || die "--baseline needs a file"; BASE=$2; shift ;;
    --verify)
      die "--verify (Tier B) is not built yet; see docs/internals/crystal-status.md.
  For now: scripts/crystal_corpus_delta.sh --prev <newest run> /tmp/x <jobs>" ;;
    *) die "unknown argument: $1 (try --help)" ;;
  esac
  shift
done

[ -f "$BASE" ] || die "no such baseline: $BASE"

# A row whose status and name ran together (a past formatting slip, e.g.
# `BUILDFAILtest_x`) lands under an empty key and would be silently skipped --
# including a PASS row, which would hide a regression. Validate the shape before
# reporting, exactly as crystal_corpus_gate.sh does.
STATUS_RE='^(PASS|DIFF|EXITDIFF|STDERRDIFF|HANG|CRASH|BUILDFAIL|BUILDTIMEOUT|REFUSED|ERROR)$'
count() { awk -v s="$1" '$1==s{n++} END{print n+0}' "$BASE"; }

bad=$(awk -v re="$STATUS_RE" 'NF && $1 !~ re { n++ } END { print n+0 }' "$BASE")
[ "$bad" = 0 ] || die "$bad malformed row(s) in $BASE (first: $(awk -v re="$STATUS_RE" 'NF && $1 !~ re { print NR": "$0; exit }' "$BASE"))"

PASS=$(count PASS);       DIFF=$(count DIFF)
EXITDIFF=$(count EXITDIFF); BUILDFAIL=$(count BUILDFAIL)
BTIMEOUT=$(count BUILDTIMEOUT)
REFUSED=$(count REFUSED); TOTAL=$(awk 'NF{n++} END{print n+0}' "$BASE")

# --- the newest completed corpus run ----------------------------------------
# An archive is only a measurement once COMPLETE exists: the driver writes it
# last, so a directory without it is an in-flight run, not evidence.
newest_run() {
  local d
  for d in $(ls -dt "$ARCHIVE"/*/ 2>/dev/null); do
    d=${d%/}
    if [ -f "$d/meta.tsv" ] && [ -f "$d/env.txt" ] && \
       [ -f "$d/results.txt" ] && [ -f "$d/COMPLETE" ]; then
      printf '%s\n' "$d"
      return 0
    fi
  done
  return 1
}

newest_full_run() {  # newest completed run whose provenance says kind=full
  local d
  for d in $(ls -dt "$ARCHIVE"/*/ 2>/dev/null); do
    d=${d%/}
    [ -f "$d/provenance.tsv" ] && [ -f "$d/results.txt" ] && [ -f "$d/COMPLETE" ] || continue
    [ "$(sed -n 's/^kind=//p' "$d/provenance.tsv" | head -1)" = full ] || continue
    printf '%s\n' "$d"
    return 0
  done
  return 1
}

RUN=""; RUN_TS=""; RUN_ISO=""; RUN_COMMITS=0; RUN_HASHES=""
RUN_PASS=""; RUN_MOVED=0
RUN_KIND=""; RUN_HEAD=""; RUN_DIRTY=""; RUN_AGE_H=""
if RUN=$(newest_run); then
  RUN_TS=${RUN##*/}
  RUN_ISO=$(printf '%s' "$RUN_TS" | sed 's/^\(....\)\(..\)\(..\)-\(..\)\(..\)\(..\)$/\1-\2-\3 \4:\5:\6/')
  RUN_PASS=$(awk '$1=="PASS"{n++} END{print n+0}' "$RUN/results.txt" 2>/dev/null)
  # Programs whose adopted verdict differs from that raw measurement: the loop
  # re-baselines in place, so a non-zero count here is adoption, not drift.
  RUN_MOVED=$(awk 'NR==FNR{s[$2]=$1; next} NF && ($2 in s) && s[$2]!=$1 {n++} END{print n+0}' \
                 "$RUN/results.txt" "$BASE")
  # provenance.tsv (written next to COMPLETE by crystal_corpus_delta.sh) names
  # the HEAD the run measured, so "commits since" is an ancestry question rather
  # than a wall-clock one. Runs from before that file exist fall back to --since.
  prov="$RUN/provenance.tsv"
  if [ -f "$prov" ]; then
    RUN_KIND=$(sed -n 's/^kind=//p' "$prov" | head -1)
    RUN_HEAD=$(sed -n 's/^head=//p' "$prov" | head -1)
    RUN_DIRTY=$(sed -n 's/^dirty=//p' "$prov" | head -1)
  fi
  if [ -n "$RUN_ISO" ]; then
    run_epoch=$(date -d "$RUN_ISO" +%s 2>/dev/null) && \
      RUN_AGE_H=$(( ($(date +%s) - run_epoch) / 3600 ))
  fi
  # Only src/ and lib/ can change what a program compiles to. Docs, the handoff
  # and the adoption commit itself cannot move a verdict, and counting them
  # would make a claim delta look explained when it is not.
  if [ -n "$RUN_HEAD" ] && [ "$RUN_HEAD" != "-" ] && \
     git rev-parse --verify --quiet "$RUN_HEAD^{commit}" >/dev/null 2>&1; then
    RUN_COMMITS=$(git log --oneline "$RUN_HEAD..HEAD" -- src lib 2>/dev/null | awk 'END{print NR+0}')
    RUN_HASHES=$(git log "$RUN_HEAD..HEAD" --format=%h -- src lib 2>/dev/null | head -4 | paste -sd' ')
  elif [ -n "$RUN_ISO" ]; then
    RUN_COMMITS=$(git log --since="$RUN_ISO" --oneline -- src lib 2>/dev/null | awk 'END{print NR+0}')
    RUN_HASHES=$(git log --since="$RUN_ISO" --format=%h -- src lib 2>/dev/null | head -4 | paste -sd' ')
  fi
fi

# --- STATE.md's claim, read as a claim --------------------------------------
# The header wraps mid-phrase, so normalise whitespace before matching.
CLAIM_PASS=""; CLAIM_ADOPTED=""; CLAIM_BUILDFAIL=""; CLAIM_REFUSED=""; CLAIM_ITER=""
CLAIM_PARSED=0; CLAIM_RUN=""; CLAIM_SRC=""
claim_field() {  # $1 = key, $2 = claim line
  printf '%s\n' "$2" | tr ' ' '\n' | sed -n "s/^$1=//p" | head -1
}
if [ -f "$STATE" ]; then
  # Preferred: the machine-readable line the handoff contract asks for,
  #   claim: pass=N diff=N exitdiff=N buildfail=N refused=N measured=RUN
  # Prose is only a fallback. The regex over the header sentence needs a
  # phrasing (`PASS **1,622** adopted ... **1,624 at HEAD**;`) that the header
  # stopped using, and nothing noticed for weeks: a parser over prose must FAIL
  # LOUDLY when it stops matching, which --check does when CLAIM_PARSED is 0.
  claim_line=$(grep -m1 -E '^claim:' "$STATE" 2>/dev/null)
  if [ -n "$claim_line" ]; then
    CLAIM_PASS=$(claim_field pass "$claim_line")
    CLAIM_BUILDFAIL=$(claim_field buildfail "$claim_line")
    CLAIM_REFUSED=$(claim_field refused "$claim_line")
    CLAIM_RUN=$(claim_field measured "$claim_line")
    [ -n "$CLAIM_PASS" ] && CLAIM_PARSED=1
    [ "$CLAIM_PARSED" = 1 ] && CLAIM_SRC=line
  fi
fi
if [ "$CLAIM_PARSED" = 0 ] && [ -f "$STATE" ]; then
  blob=$(head -c 4000 "$STATE" | tr '\n' ' ' | tr -s ' ')
  # The PASS sentence carries both numbers:
  #   PASS **1,622** adopted from `run` (0 regressions), **1,624 at HEAD** (...);
  # The at-HEAD phrasing varies ("expected at HEAD" while a run is pending
  # adoption, "at HEAD" after one is), so read the whole sentence up to the next
  # ';' and take its HEAD bold number. Anchoring on "adopted" keeps the other
  # bold numbers in the header (DIFF, BUILDFAIL, REFUSED) out of it.
  claim_seg=$(printf '%s' "$blob" | grep -oE 'PASS \*\*[0-9][0-9,]*\*\* adopted[^;]*;' | head -1)
  CLAIM_ADOPTED=$(printf '%s' "$claim_seg" | grep -oE '\*\*[0-9][0-9,]*\*\* adopted' | head -1 | tr -dc '0-9')
  CLAIM_PASS=$(printf '%s' "$claim_seg" | grep -oE '\*\*[0-9][0-9,]* (expected at HEAD|at HEAD)\*\*' | head -1 | tr -dc '0-9')
  CLAIM_BUILDFAIL=$(printf '%s' "$blob" | grep -oE 'BUILDFAIL \*\*[0-9][0-9,]* (expected at HEAD|at HEAD)' | head -1 | tr -dc '0-9')
  CLAIM_REFUSED=$(printf '%s' "$blob" | grep -oE 'REFUSED \*\*[0-9][0-9,]* (expected at HEAD|at HEAD)' | head -1 | tr -dc '0-9')
  CLAIM_ITER=$(printf '%s' "$blob" | grep -oE 'iteration [0-9]+' | head -1 | awk '{print $2}')
  [ -n "$CLAIM_PASS" ] && CLAIM_PARSED=1
  [ "$CLAIM_PARSED" = 1 ] && CLAIM_SRC=prose
fi
CLAIM_SHOW=${CLAIM_PASS:-$CLAIM_ADOPTED}

# --- DIFF dispositions -------------------------------------------------------
D_FIX=0; D_STRUCT=0; D_ENV=0
if [ -f "$INVENTORY" ]; then
  read -r D_FIX D_STRUCT D_ENV < <(awk -F'\t' '!/^#/ && NF>=3 { c[$3]++ }
      END { printf "%d %d %d\n", c["fixable"]+0, c["structural"]+0, c["environmental"]+0 }' "$INVENTORY")
fi

# --- trend -------------------------------------------------------------------
TREND_ROWS=""
if [ -f "$ARCHIVE/history.tsv" ]; then
  TREND_ROWS=$(awk -F'\t' 'NR>1 && $2!="" { print $2 }' "$ARCHIVE/history.tsv" | tail -n "$TREND" | paste -sd' ')
fi

HEAD_HASH=$(git rev-parse --short HEAD 2>/dev/null || echo '?')
DIRTY=$(git status --porcelain 2>/dev/null | awk 'END{print NR+0}')

# --- report ------------------------------------------------------------------
pct() { awk -v a="$1" -v b="$2" 'BEGIN{ if (b>0) printf "%.1f%%", 100*a/b; else printf "-" }'; }
thou() { awk -v n="$1" 'BEGIN{ s=sprintf("%d", n); out=""; while (length(s)>3) { out=","substr(s,length(s)-2) out; s=substr(s,1,length(s)-3) } print s out }'; }

if [ "$JSON" = 1 ]; then
  printf '{\n'
  printf '  "head": "%s", "dirty_files": %s, "corpus": %s,\n' "$HEAD_HASH" "$DIRTY" "$TOTAL"
  printf '  "measured": {\n'
  printf '    "baseline": "%s", "run": %s, "run_time": %s,\n' \
    "$BASE" "${RUN:+\"${RUN##*/}\"}" "${RUN:+\"$RUN_ISO\"}"; printf '    "pass": %s, "diff": %s, "exitdiff": %s, "buildfail": %s,\n' "${PASS:-0}" "$DIFF" "$EXITDIFF" "$BUILDFAIL"
  printf '    "buildtimeout": %s, "refused": %s, "total": %s,\n' "$BTIMEOUT" "$REFUSED" "$TOTAL"
  printf '    "emitter_commits_since_run": %s, "verdicts_rebaselined": %s\n' "$RUN_COMMITS" "$RUN_MOVED"
  printf '  },\n'
  printf '  "claimed": {\n'
  printf '    "source": "%s", "iteration": %s, "pass": %s, "buildfail": %s, "refused": %s\n' \
    "$STATE" "${CLAIM_ITER:-null}" "${CLAIM_PASS:-null}" "${CLAIM_BUILDFAIL:-null}" "${CLAIM_REFUSED:-null}"
  printf '  },\n'
  printf '  "diff_inventory": { "fixable": %s, "structural": %s, "environmental": %s },\n' "$D_FIX" "$D_STRUCT" "$D_ENV"
  printf '  "trend_pass": [%s]\n' "$(printf '%s' "$TREND_ROWS" | sed 's/ /, /g')"
  printf '}\n'
  [ "$CHECK" = 1 ] || exit 0
else
  printf 'crystal-status: HEAD %s (dirty files: %s) -- corpus %s programs\n\n' \
    "$HEAD_HASH" "$DIRTY" "$TOTAL"
  printf '  %-11s %7s  %7s   %s\n' 'verdict' 'count' 'share' 'provenance'
  printf '  %-11s %7s  %7s   %s\n' 'PASS' "$PASS" "$(pct "$PASS" "$TOTAL")" \
    "measured @ ${RUN_TS:-no run on disk}"
  printf '  %-11s %7s  %7s   %s\n' 'DIFF' "$DIFF" "$(pct "$DIFF" "$TOTAL")" \
    "${D_FIX:-0} fixable / ${D_STRUCT:-0} structural / ${D_ENV:-0} environmental"
  printf '  %-11s %7s  %7s\n' 'EXITDIFF' "$EXITDIFF" "$(pct "$EXITDIFF" "$TOTAL")"
  printf '  %-11s %7s  %7s\n' 'BUILDFAIL' "$BUILDFAIL" "$(pct "$BUILDFAIL" "$TOTAL")"
  [ "$BTIMEOUT" = 0 ] || printf '  %-11s %7s  %7s\n' 'BUILDTIMEOUT' "$BTIMEOUT" "$(pct "$BTIMEOUT" "$TOTAL")"
  printf '  %-11s %7s  %7s\n' 'REFUSED' "$REFUSED" "$(pct "$REFUSED" "$TOTAL")"
  printf '  %s\n' '---------------------------------------------'
  printf '  %-11s %7s  %7s\n\n' 'total' "$TOTAL" '100%'

  if [ -n "$RUN_TS" ]; then
    printf '  measured: %s, %s PASS at that HEAD' "$RUN_TS" "$RUN_PASS"
    [ -z "$RUN_AGE_H" ] || printf ' (%sh old%s)' "$RUN_AGE_H" "${RUN_KIND:+, $RUN_KIND run}"
    [ -z "$RUN_DIRTY" ] || [ "$RUN_DIRTY" = 0 ] || printf ' [measured on a DIRTY tree: %s path(s)]' "$RUN_DIRTY"
    [ "$RUN_MOVED" = 0 ] || printf ' (%s verdicts re-baselined in place since)' "$RUN_MOVED"
    printf '\n'
    if [ "$RUN_COMMITS" -gt 0 ]; then
      printf '  since then: %s emitter/runtime commit(s)\n' "$RUN_COMMITS"
      git log --since="$RUN_ISO" --format='               %h %s' -- src lib 2>/dev/null | head -4 | cut -c1-110
    else
      printf '  since then: no emitter/runtime commits\n'
    fi
  fi
  if [ -n "$CLAIM_SHOW" ]; then
    printf '  claimed:   PASS %s at HEAD' "$(thou "$CLAIM_SHOW")"
    [ -z "$CLAIM_BUILDFAIL" ] || printf ' / BUILDFAIL %s' "$(thou "$CLAIM_BUILDFAIL")"
    [ -z "$CLAIM_REFUSED" ]  || printf ' / REFUSED %s' "$(thou "$CLAIM_REFUSED")"
    [ -z "$CLAIM_ITER" ] || printf '  (STATE.md iteration %s)' "$CLAIM_ITER"
    if [ "$CLAIM_SRC" = line ]; then
      printf ' -- from STATE.md'"'"'s claim line\n'
    else
      printf ' -- UNVERIFIED prose, not a measurement\n'
    fi
    if [ -n "$RUN_PASS" ] && [ "$CLAIM_SHOW" != "$RUN_PASS" ]; then
      adelta=$(awk -v a="$CLAIM_SHOW" -v b="$RUN_PASS" 'BEGIN{print a-b}')
      if [ "$adelta" -gt 0 ]; then
        printf '             claim exceeds the measured run by +%s PASS, with %s emitter commit(s) since that run;\n' \
          "$adelta" "$RUN_COMMITS"
        printf '             verify with: scripts/crystal_corpus_delta.sh --prev %s /tmp/crystal-verify\n' "$RUN"
      else
        printf '             claim is %s PASS BELOW the measured run -- the header is stale;\n' "${adelta#-}"
        printf '             the measured run already covers it: %s\n' "$RUN"
      fi
    fi
  fi
  [ -n "$TREND_ROWS" ] && printf '  PASS trend (last %s runs): %s\n' \
    "$(printf '%s' "$TREND_ROWS" | wc -w | tr -d ' ')" "$TREND_ROWS"
  printf '\n'
fi

# --- --check: is the bookkeeping itself sound? -------------------------------
[ "$CHECK" = 1 ] || exit 0

rc=0
ok()   { printf '  ok    %s\n' "$*"; }
fail() { printf '  FAIL  %s\n' "$*"; rc=1; }
info() { printf '  info  %s\n' "$*"; }

printf 'crystal-status --check:\n'
[ -f "$STATE" ] && ok "STATE.md present (claim parsed: PASS ${CLAIM_PASS:-?})" \
                || printf '  warn  no %s (claim unavailable)\n' "$STATE"

# Is a driver writing THIS checkout? Informational, never a defect: a stopped
# loop is a legitimate state. Several unrelated loops can run on one host, so a
# process counts only when the directory it chdir'd to is this repo (the driver
# cds there itself) AND `agent_loop.sh` is its own argv element -- the argv test
# rejects a `bash -c '... agent_loop.sh ...'` launcher whose command STRING
# merely contains the name.
loop_pids() {
  local p cwd
  [ -d /proc ] || return 2
  command -v pgrep >/dev/null 2>&1 || return 2
  for p in $(pgrep -f 'agent_loop\.sh' 2>/dev/null); do
    [ "$p" = "$$" ] && continue
    cwd=$(readlink "/proc/$p/cwd" 2>/dev/null) || continue
    [ "$cwd" = "$REPO" ] || continue
    tr '\0' '\n' < "/proc/$p/cmdline" 2>/dev/null |
      grep -qxE '([^[:space:]]*/)?agent_loop\.sh' || continue
    printf '%s\n' "$p"
  done
}

loop_list=$(loop_pids); loop_rc=$?
if [ -f .agent-loop/STOP ]; then
  stop_present=1
else
  stop_present=0
fi
if [ "$loop_rc" = 2 ]; then
  info 'crystalizer loop: unknown (no /proc or pgrep on this host; cannot identify the writer)'
elif [ -n "$loop_list" ]; then
  if [ "$stop_present" = 1 ]; then
    stop_note=' -- .agent-loop/STOP present: it finishes the step in flight, then exits'
  else
    stop_note=''
  fi
  info "crystalizer loop: RUNNING for this tree (pid $(printf '%s' "$loop_list" | tr '\n' ',' | sed 's/,$//'))${stop_note}"
else
  if [ "$stop_present" = 1 ]; then
    stop_note=' -- .agent-loop/STOP is present, so a newly started driver would exit instead of working'
  else
    stop_note=''
  fi
  info "crystalizer loop: stopped (no driver writing this tree)${stop_note}"
fi

list=$(bash scripts/crystal_corpus_list.sh 2>/dev/null) || list=""
if [ -n "$list" ]; then
  n=$(printf '%s\n' "$list" | awk 'NF{n++} END{print n+0}')
  [ "$n" = "$TOTAL" ] && ok "baseline rows equal the corpus size ($n)" \
                      || fail "baseline has $TOTAL rows, corpus list has $n"
  # The corpus list is paths (test/foo.rb); the ledger is keyed by
  # crystal_key: repo-relative path, '/' -> '_', '.rb' stripped.
  missing=$(printf '%s\n' "$list" | awk '
      NR==FNR { k=$0; sub(/^\.\//,"",k); gsub(/\//,"_",k); sub(/\.rb$/,"",k); seen[k]=1; next }
      NF && !($2 in seen) { n++ }
      END { print n+0 }' - "$BASE")
  [ "$missing" = 0 ] && ok "every adopted verdict names a corpus program" \
                     || fail "$missing adopted verdict(s) name no corpus program"
else
  printf '  warn  crystal_corpus_list.sh produced nothing; skipped membership\n'
fi

if [ -f "$INVENTORY" ]; then
  diffn=$(awk '$1=="DIFF"{n++} END{print n+0}' "$BASE")
  inv=$(awk '!/^#/ && NF>=3 {n++} END{print n+0}' "$INVENTORY")
  [ "$diffn" = "$inv" ] && ok "DIFF inventory covers every DIFF ($inv rows)" \
                        || fail "inventory has $inv rows for $diffn DIFFs"
fi
if bash scripts/crystal_diff_inventory.sh "$BASE" >/dev/null 2>&1; then
  ok "crystal_diff_inventory.sh accepts the ledger"
else
  fail "crystal_diff_inventory.sh rejects the ledger (run it for detail)"
fi

# Freshness. Every check above is a SHAPE check, and a stale but self-consistent
# baseline passes all of them: that is exactly how the ledger sat 159 PASSes
# behind for five days while the gate stayed green. These are the assertions
# that say "the ledger is old, measure again".
MAX_AGE_H=${CRYSTAL_STATUS_MAX_AGE_H:-24}
MAX_COMMITS=${CRYSTAL_STATUS_MAX_COMMITS:-10}
FULL_MAX_AGE_H=${CRYSTAL_STATUS_FULL_MAX_AGE_H:-168}
if [ -z "$RUN_TS" ]; then
  fail "no completed corpus run on disk (.agent-loop/corpus/*/COMPLETE)"
else
  if [ -z "$RUN_AGE_H" ]; then
    printf '  warn  cannot age %s from its directory name\n' "$RUN_TS"
  elif [ "$RUN_AGE_H" -le "$MAX_AGE_H" ]; then
    ok "newest run is ${RUN_AGE_H}h old (limit ${MAX_AGE_H}h)"
  else
    fail "newest run is ${RUN_AGE_H}h old (limit ${MAX_AGE_H}h): run the corpus"
  fi
  if [ "$RUN_COMMITS" -le "$MAX_COMMITS" ]; then
    ok "$RUN_COMMITS emitter commit(s) since the measured run (limit $MAX_COMMITS)"
  else
    fail "$RUN_COMMITS emitter commit(s) since the measured run (limit $MAX_COMMITS): measure again"
  fi
  if bash scripts/crystal_diff_inventory.sh "$RUN/results.txt" >/dev/null 2>&1; then
    ok "the newest run's DIFFs are all classified"
  else
    fail "the newest run has DIFF program(s) with no inventory row ($RUN/inventory-check.txt)"
  fi
  drift=$(awk 'NR==FNR{s[$2]=$1; next} NF && (!($2 in s) || s[$2]!=$1) {d++} END{print d+0}' \
            "$RUN/results.txt" "$BASE")
  if [ "$drift" = 0 ]; then
    ok "the baseline carries the newest run's verdicts"
  else
    printf '  warn  %s key(s) in the newest run differ from the baseline -- adoption owed\n' "$drift"
  fi
  if FULL_RUN=$(newest_full_run); then
    FULL_TS=${FULL_RUN##*/}
    FULL_EPOCH=$(date -d "$(printf '%s' "$FULL_TS" | sed 's/^\(....\)\(..\)\(..\)-\(..\)\(..\)\(..\)$/\1-\2-\3 \4:\5:\6/')" +%s 2>/dev/null)
    FULL_AGE_H=$(( ($(date +%s) - ${FULL_EPOCH:-$(date +%s)}) / 3600 ))
    if [ "$FULL_AGE_H" -le "$FULL_MAX_AGE_H" ]; then
      ok "newest full run is ${FULL_AGE_H}h old (limit ${FULL_MAX_AGE_H}h)"
    else
      fail "newest full run is ${FULL_AGE_H}h old (limit ${FULL_MAX_AGE_H}h): run one full"
    fi
  else
    printf '  warn  no provenance-recorded full run yet (the next corpus leg makes one)\n'
  fi
  if [ -n "$CLAIM_RUN" ] && [ "$CLAIM_RUN" != "${RUN##*/}" ]; then
    printf '  warn  claim names run %s, newest on disk is %s\n' "$CLAIM_RUN" "${RUN##*/}"
  fi
fi
if [ -f "$STATE" ] && [ "$CLAIM_PARSED" = 0 ]; then
  fail "STATE.md has no parseable claim line (expected 'claim: pass=N ... measured=RUN')"
fi

if [ -f "$ARCHIVE/history.tsv" ] && [ -n "$RUN_PASS" ]; then
  last=$(awk -F'\t' 'NR>1{last=$2} END{print last+0}' "$ARCHIVE/history.tsv")
  [ "$last" = "$RUN_PASS" ] && ok "history.tsv tail agrees with the newest run ($last)" \
                            || printf '  warn  history.tsv tail PASS %s != newest run PASS %s\n' "$last" "$RUN_PASS"
fi

[ "$rc" = 0 ] && echo 'crystal-status --check: PASS' || echo 'crystal-status --check: FAIL'
[ "$rc" = 0 ] || exit 3
