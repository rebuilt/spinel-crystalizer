#!/usr/bin/env bash
# BUILDFAIL-frontier survey for the Crystal backend (E8).
#
# The two refusal surveys -- crystal_refuse_survey.sh (first-obstacle histogram)
# and crystal_obstacle_survey.sh (sole-obstacle histogram) -- read the EMITTER's
# refusal reasons. They are therefore blind to the BUILDFAIL frontier: a program
# the emitter happily translates but Crystal's own compiler then rejects never
# enters a refusal bucket, so a rung aimed at the biggest `only` bucket can miss
# a larger, invisible pile of near-misses that only need one emitter fix.
#
# This survey closes that gap. It reads an existing corpus run's results
# directory (scripts/crystal_corpus.sh writes `logs/<key>.build` holding each
# program's Crystal build stderr), takes the FIRST compiler error of every
# BUILDFAIL program, normalizes it, and prints the clusters.
#
# A cluster of size N is an UPPER BOUND on a fix's PASS gain: the first error
# only pins the first obstacle, and a program usually has more behind it. The
# `example` column names one program (and the emitted source line the compiler
# pointed at) so a candidate can be triaged at `work/<key>.cr`.
#
# Normalization (deliberately coarse, and the only thing that moves the buckets):
#   1. strip ANSI color escapes;
#   2. keep only the FIRST `Error: ` line of the log;
#   3. replace every parenthesized group `(...)` with `(…)` (so `Array(SpValue)`
#      and `Array(Int64)` share an `Array(…)` bucket, and `(given 2, expected 1)`
#      collapses), applied twice to fold one nesting level.
#
# Usage: crystal_buildfail_survey.sh <corpus-results-dir> [min-count]
#        e.g. crystal_buildfail_survey.sh /tmp/opencode/full_run1 2
set -u
cd "$(git rev-parse --show-toplevel)" || exit 1
DIR="${1:?usage: crystal_buildfail_survey.sh <corpus-results-dir> [min-count]}"
MIN="${2:-2}"
RES="$DIR/results.txt"
LOGS="$DIR/logs"
[ -f "$RES" ] || { echo "crystal-buildfail-survey: no results file: $RES" >&2; exit 2; }
[ -d "$LOGS" ] || { echo "crystal-buildfail-survey: no logs dir: $LOGS" >&2; exit 2; }

# The BUILDFAIL keys, one per line.
keys=$(awk '$1=="BUILDFAIL"{print $2}' "$RES" | sort)
n=$(printf '%s\n' "$keys" | grep -c .)

# Build timeouts have no compiler error to cluster, but they are part of the
# same frontier: report them separately rather than folding them into BUILDFAIL.
timeouts=$(awk '$1=="BUILDTIMEOUT"{print $2}' "$RES" | sort)
nt=$(printf '%s\n' "$timeouts" | grep -c .)

if [ "$n" -eq 0 ]; then
  if [ "$nt" -gt 0 ]; then
    echo "crystal-buildfail-survey: no BUILDFAIL rows in $RES"
    echo "build timeouts: $nt (no compiler error to cluster)"
    printf '%s\n' "$timeouts" | sed 's/^/  /'
  else
    echo "crystal-buildfail-survey: no BUILDFAIL or BUILDTIMEOUT rows in $RES"
  fi
  exit 0
fi

# One awk pass over the build logs. `first.txt` collects "<norm>\t<key>\t<line>"
# for every BUILDFAIL program; the histogram and the example picker both read it.
out=$(mktemp)
trap 'rm -f "$out"' EXIT
printf '%s\n' "$keys" | while read -r k; do
  [ -n "$k" ] || continue
  [ -f "$LOGS/$k.build" ] || { printf '%s\t%s\t%s\n' "(no build log)" "$k" "" >> "$out"; continue; }
  awk -v key="$k" '
    function norm(s) {
      gsub(/\x1b\[[0-9;]*m/, "", s)
      gsub(/\([^()]*\)/, "(…)", s)
      gsub(/\([^()]*\)/, "(…)", s)
      return s
    }
    /^Error: / && msg == "" { msg = norm(substr($0, 8)) }
    /^In / && loc == "" { loc = $0 }
    /^ *[0-9]+ \| / && src == "" { src = $0; sub(/^[^|]*\| /, "", src) }
    END {
      if (msg == "") msg = "(no Error: line)"
      printf "%s\t%s\t%s\n", msg, key, src
    }
  ' "$LOGS/$k.build" >> "$out"
done

echo "programs: $n   results: $RES"
if [ "$nt" -gt 0 ]; then
  echo "build timeouts: $nt (no compiler error to cluster)"
  printf '%s\n' "$timeouts" | sed 's/^/  /'
fi
echo
echo "=== BUILDFAIL first-error clusters (>= $MIN) ==="
awk -F'\t' -v min="$MIN" '
  { c[$1]++; if (!($1 in ex)) ex[$1] = $2 ": " $3 }
  END { for (k in c) if (c[k] >= min) printf "%d\t%s\t%s\n", c[k], k, ex[k] }
' "$out" | sort -rn | awk -F'\t' '{ printf "%6d  %s\n     e.g. %s\n", $1, $2, $3 }'
echo
echo "=== tail ==="
awk -F'\t' '
  { c[$1]++; tot++ }
  END { for (k in c) if (c[k] == 1) sing++; printf "  %d singleton(s) across %d BUILDFAIL program(s)\n", sing, tot }
' "$out"
awk -F'\t' -v min="$MIN" '
  { c[$1]++; if (!($1 in ex)) ex[$1] = $2 }
  END { for (k in c) if (c[k] < min) printf "%d\t%s\t%s\n", c[k], k, ex[k] }
' "$out" | sort -rn | awk -F'\t' '{ printf "     %d  %s  (e.g. %s)\n", $1, $2, $3 }' | head -50
