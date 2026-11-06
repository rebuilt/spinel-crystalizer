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
#                     membership, DIFF inventory) and exit 3 on any defect
#   --baseline FILE   verdict ledger to report (default:
#                     test/crystal_corpus_baseline.txt)
#
# Environment:
#   CRYSTAL_STATUS_TREND   how many corpus runs to show in the trend (default 6)
#   CRYSTAL_STATUS_STATE   the handoff whose "at HEAD" claim is read (default
#                          .agent-loop/STATE.md; set it to test other phrasings)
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

RUN=""; RUN_TS=""; RUN_ISO=""; RUN_COMMITS=0; RUN_HASHES=""
RUN_PASS=""; RUN_MOVED=0
if RUN=$(newest_run); then
  RUN_TS=${RUN##*/}
  RUN_ISO=$(printf '%s' "$RUN_TS" | sed 's/^\(....\)\(..\)\(..\)-\(..\)\(..\)\(..\)$/\1-\2-\3 \4:\5:\6/')
  RUN_PASS=$(awk '$1=="PASS"{n++} END{print n+0}' "$RUN/results.txt" 2>/dev/null)
  # Programs whose adopted verdict differs from that raw measurement: the loop
  # re-baselines in place, so a non-zero count here is adoption, not drift.
  RUN_MOVED=$(awk 'NR==FNR{s[$2]=$1; next} NF && ($2 in s) && s[$2]!=$1 {n++} END{print n+0}' \
                 "$RUN/results.txt" "$BASE")
  # Only src/ and lib/ can change what a program compiles to. Docs, the handoff
  # and the adoption commit itself cannot move a verdict, and counting them
  # would make a claim delta look explained when it is not.
  if [ -n "$RUN_ISO" ]; then
    RUN_COMMITS=$(git log --since="$RUN_ISO" --oneline -- src lib 2>/dev/null | awk 'END{print NR}')
    RUN_HASHES=$(git log --since="$RUN_ISO" --format=%h -- src lib 2>/dev/null | head -4 | paste -sd' ')
  fi
fi

# --- STATE.md's claim, read as a claim --------------------------------------
# The header wraps mid-phrase, so normalise whitespace before matching.
CLAIM_PASS=""; CLAIM_ADOPTED=""; CLAIM_BUILDFAIL=""; CLAIM_REFUSED=""; CLAIM_ITER=""
if [ -f "$STATE" ]; then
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
    printf ' -- UNVERIFIED prose, not a measurement\n'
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

printf 'crystal-status --check:\n'
[ -f "$STATE" ] && ok "STATE.md present (claim parsed: PASS ${CLAIM_PASS:-?})" \
                || printf '  warn  no %s (claim unavailable)\n' "$STATE"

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
if bash scripts/crystal_diff_inventory.sh >/dev/null 2>&1; then
  ok "crystal_diff_inventory.sh accepts the ledger"
else
  fail "crystal_diff_inventory.sh rejects the ledger (run it for detail)"
fi

if [ -f "$ARCHIVE/history.tsv" ] && [ -n "$RUN_PASS" ]; then
  last=$(awk -F'\t' 'NR>1{last=$2} END{print last+0}' "$ARCHIVE/history.tsv")
  [ "$last" = "$RUN_PASS" ] && ok "history.tsv tail agrees with the newest run ($last)" \
                            || printf '  warn  history.tsv tail PASS %s != newest run PASS %s\n' "$last" "$RUN_PASS"
fi

[ "$rc" = 0 ] && echo 'crystal-status --check: PASS' || echo 'crystal-status --check: FAIL'
[ "$rc" = 0 ] || exit 3
