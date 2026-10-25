#!/usr/bin/env bash
# DIFF inventory for the Crystal backend.
#
# Every program the corpus runner reports as DIFF is a known, visible
# Ruby-vs-Crystal disagreement. This script makes the inventory executable:
# each DIFF key must have exactly one row in test/crystal_diff_inventory.tsv,
# and each row must belong to a current DIFF (so a fixed divergence has to be
# removed from the inventory rather than left to rot).
#
# The inventory has three tab-separated columns:
#
#   key<TAB>family<TAB>disposition
#
# disposition is one of:
#   fixable       an emitter/runtime change can close it
#   structural    needs a value-model or representation change
#   environmental libm/regex/platform/engine behavior, not an emitter bug
#
# Usage: crystal_diff_inventory.sh [results-or-baseline]
#        default: test/crystal_corpus_baseline.txt
#
# Exit 0 only when every current DIFF is classified and no row is stale.
set -u
cd "$(git rev-parse --show-toplevel)" || exit 1
RESULTS="${1:-test/crystal_corpus_baseline.txt}"
INV="${CRYSTAL_DIFF_INVENTORY:-test/crystal_diff_inventory.tsv}"
[ -f "$RESULTS" ] || { echo "crystal-diff-inventory: no such results file: $RESULTS" >&2; exit 2; }
[ -f "$INV" ]     || { echo "crystal-diff-inventory: no such inventory: $INV" >&2; exit 2; }

tmp=$(mktemp -d /tmp/spinel-crystal-diff-inventory.XXXXXX)
trap 'rm -rf "$tmp"' EXIT

awk '$1=="DIFF"{print $2}' "$RESULTS" | sort -u > "$tmp/diffs"

# Validate the inventory shape and write the normalized rows to $tmp/rows.
if ! awk -F'\t' -v OFS='\t' '
  /^[[:space:]]*#/ || NF == 0 { next }
  {
    key = $1; family = $2; disp = $3
    gsub(/^[[:space:]]+|[[:space:]]+$/, "", key)
    gsub(/^[[:space:]]+|[[:space:]]+$/, "", family)
    gsub(/^[[:space:]]+|[[:space:]]+$/, "", disp)
    if (NF != 3 || key == "" || family == "" || disp == "") {
      printf "malformed row %d: expected key<TAB>family<TAB>disposition\n", NR > "/dev/stderr"
      bad = 1; next
    }
    if (key in seen) {
      printf "duplicate row %d for %s\n", NR, key > "/dev/stderr"
      bad = 1; next
    }
    seen[key] = 1
    if (disp !~ /^(fixable|structural|environmental)$/) {
      printf "row %d: unknown disposition %s (want fixable, structural, or environmental)\n", NR, disp > "/dev/stderr"
      bad = 1; next
    }
    print key, family, disp
  }
  END { exit bad }
' "$INV" > "$tmp/rows"; then
  echo "crystal-diff-inventory: FAIL (malformed inventory)" >&2
  exit 2
fi

cut -f1 "$tmp/rows" | sort -u > "$tmp/classified"
comm -23 "$tmp/diffs" "$tmp/classified" > "$tmp/unclassified"
comm -13 "$tmp/diffs" "$tmp/classified" > "$tmp/stale"

bad=0
if [ -s "$tmp/unclassified" ]; then
  echo "crystal-diff-inventory: unclassified DIFF(s):" >&2
  sed 's/^/  /' "$tmp/unclassified" >&2
  bad=1
fi
if [ -s "$tmp/stale" ]; then
  echo "crystal-diff-inventory: stale inventory row(s) (no longer DIFF):" >&2
  sed 's/^/  /' "$tmp/stale" >&2
  bad=1
fi
[ "$bad" = 0 ] || exit 1

n=$(wc -l < "$tmp/diffs")
echo "crystal-diff-inventory: PASS ($n DIFF programs classified)"
echo "--- by disposition ---"
awk -F'\t' '{c[$3]++} END {for (k in c) printf "%-14s %d\n", k, c[k]}' "$tmp/rows" | sort
echo "--- by family ---"
awk -F'\t' '{c[$2]++} END {for (k in c) printf "%-26s %d\n", k, c[k]}' "$tmp/rows" | sort
