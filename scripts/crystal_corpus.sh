#!/usr/bin/env bash
# Corpus runner for the Crystal backend.
#
# Things this gets right that a naive `xargs -P` loop does not:
#
#  1. Every build gets its OWN CRYSTAL_CACHE_DIR. Sharing one cache across
#     parallel `crystal build` invocations corrupts it and produces ~90 bogus
#     "compiler bug" reports that look exactly like real failures.
#  2. Reference (CRuby) and generated-program output are compared SERIALLY,
#     after all builds finish. Comparing while builds are still running mixes
#     partial results.
#  3. Build failures, timeouts, and output differences are reported separately.
#     A BUILDFAIL is a rejected translation; a BUILDTIMEOUT is a build that did
#     not finish; a DIFF is a translation that compiles and disagrees with Ruby.
#  4. Work files are keyed by the repo-RELATIVE path, not the basename. The
#     corpus has duplicate basenames in subdirectories (test/main.rb,
#     test/require/main.rb, test/collect/seed/main.rb all basename to `main`),
#     so a basename key silently overwrote one with another: four programs were
#     never built or compared, and every reported total was short by four.
#     `crystal_key` maps the path to a flat unique id.
#
# Status vocabulary (one STATUS<space>key row in results.txt):
#
#   REFUSED       spinel refused the program at its Ruby source line
#   BUILDFAIL     Crystal rejected the emitted program
#   BUILDTIMEOUT  `crystal build` exceeded CRYSTAL_CORPUS_BUILD_TIMEOUT
#   HANG          CRuby or the generated binary exceeded CRYSTAL_CORPUS_RUN_TIMEOUT
#   CRASH         either side died on a signal (exit status >= 128)
#   DIFF          both ran, but stdout differs
#   EXITDIFF      stdout matches, but the exit statuses differ
#   STDERRDIFF    stdout and exit status match, but stderr differs; only
#                 reported when CRYSTAL_CORPUS_STDERR=1
#   PASS          stdout is byte-identical and the exit status matches (and,
#                 with CRYSTAL_CORPUS_STDERR=1, stderr is byte-identical too)
#   ERROR         the harness could not run one side (missing binary/tool)
#
# The old runner compared `$(ruby ...)` with `$(timeout ... binary ...)` using
# `[ "$ref" = "$got" ]`. That checked stdout after stripping trailing newlines,
# ignored the exit status, and could not tell a timeout from a clean run: a
# program that printed the right prefix and then hung was counted as PASS. The
# file-based `cmp` and explicit status checks below close those holes.
#
# Usage: crystal_corpus.sh <list-of-ruby-files> <outdir> [jobs]
#
# Environment:
#   CRYSTAL_CORPUS_BUILD_TIMEOUT  seconds per Crystal build (default 300)
#   CRYSTAL_CORPUS_RUN_TIMEOUT    seconds per program run (default 30)
#   CRYSTAL_CORPUS_STDERR=1       also require byte-identical stderr
#   RUBY                          Ruby executable (default `ruby`)
#   CRYSTAL                       Crystal executable (default `crystal`)
#
# Build the full-corpus list with scripts/crystal_corpus_list.sh, which filters
# `test/promote_*.rb` (only defined under --int-overflow=promote, which this
# target does not implement) and `test/crystal_struct.rb` (a whole-file test run
# by crystal_difference_test.sh), then compare the result to the committed
# baseline with crystal_corpus_gate.sh.
set -u
LIST="${1:?usage: crystal_corpus.sh <list-of-ruby-files> <outdir> [jobs]}"
OUT="${2:?usage: crystal_corpus.sh <list-of-ruby-files> <outdir> [jobs]}"
JOBS="${3:-12}"
BUILD_TIMEOUT="${CRYSTAL_CORPUS_BUILD_TIMEOUT:-300}"
RUN_TIMEOUT="${CRYSTAL_CORPUS_RUN_TIMEOUT:-30}"
CHECK_STDERR="${CRYSTAL_CORPUS_STDERR:-0}"
RUBY="${RUBY:-ruby}"
CRYSTAL="${CRYSTAL:-crystal}"

cd "$(git rev-parse --show-toplevel)" || exit 1
REPO=$PWD
# The delta runner hashes the emitted Crystal with the emission-manifest pass and
# then has the corpus re-emit the changed programs. Both must use the same
# emitter, so allow an override instead of pinning the path here.
SPINEL="${SPINEL:-$REPO/bin/spinel}"

[ -f "$LIST" ] || { echo "crystal-corpus: no such list: $LIST" >&2; exit 2; }
[ -x "$SPINEL" ] || { echo "crystal-corpus: spinel not built: $SPINEL" >&2; exit 2; }
command -v "$RUBY" >/dev/null 2>&1 || { echo "crystal-corpus: '$RUBY' not found" >&2; exit 2; }
command -v "$CRYSTAL" >/dev/null 2>&1 || { echo "crystal-corpus: '$CRYSTAL' not found" >&2; exit 2; }
command -v timeout >/dev/null 2>&1 || { echo "crystal-corpus: 'timeout' not found" >&2; exit 2; }

WORK="$OUT/work"; CACHE="$OUT/cache"; LOGS="$OUT/logs"
rm -rf "$OUT"; mkdir -p "$WORK" "$CACHE" "$LOGS"
NORM_LIST="$OUT/list.txt"
grep -v '^[[:space:]]*$' "$LIST" | sort -u > "$NORM_LIST"

# A flat, unique, filesystem-safe id for a corpus program. Two different sources
# must never map to the same id, or one result silently replaces the other.
crystal_key() {
  local f="$1" r
  r="${f#"$REPO"/}"
  r="${r#./}"
  printf '%s' "$r" | tr '/' '_' | sed 's/\.rb$//'
}
export -f crystal_key; export REPO

emit_one() {
  local f="$1" n cr rc
  n=$(crystal_key "$f")
  cr="$WORK/$n.cr"
  if ! "$SPINEL" --target crystal "$f" -S >"$cr" 2>"$LOGS/$n.emit"; then
    echo "REFUSED" > "$LOGS/$n.status"; return
  fi
  CRYSTAL_CACHE_DIR="$CACHE/$n" timeout "$BUILD_TIMEOUT" "$CRYSTAL" build --release \
    -o "$WORK/$n.bin" "$cr" >"$LOGS/$n.build" 2>&1
  rc=$?
  case "$rc" in
    0)   echo "BUILT" > "$LOGS/$n.status" ;;
    124|137) echo "BUILDTIMEOUT" > "$LOGS/$n.status" ;;
    *)   echo "BUILDFAIL" > "$LOGS/$n.status" ;;
  esac
}
export -f emit_one
export SPINEL WORK CACHE LOGS BUILD_TIMEOUT CRYSTAL

xargs -P "$JOBS" -I{} bash -c 'emit_one "$@"' _ {} < "$NORM_LIST"

# Serial phase: reference and comparison. No parallelism here on purpose.
#
# The list is read on fd 3, not stdin, and the programs get stdin from
# /dev/null. A test program that reads stdin would otherwise consume the LIST
# itself: the loop would see EOF early and silently report only the programs up
# to that point, with a correct-looking totals block for the truncated set.
: > "$OUT/results.txt"
REF_OUT="$OUT/ref.out"; REF_ERR="$OUT/ref.err"
GOT_OUT="$OUT/got.out"; GOT_ERR="$OUT/got.err"

row() { printf '%-11s %s\n' "$1" "$2" >> "$OUT/results.txt"; }

while read -r f <&3; do
  [ -n "$f" ] || continue
  n=$(crystal_key "$f")
  st=$(cat "$LOGS/$n.status" 2>/dev/null || true)
  rm -f "$LOGS/$n.reason" "$LOGS/$n.diff"

  case "$st" in
    REFUSED|BUILDFAIL|BUILDTIMEOUT)
      row "$st" "$n"; continue ;;
    BUILT) ;;
    *)
      printf 'the emit phase left status %s\n' "${st:-<missing>}" > "$LOGS/$n.reason"
      row ERROR "$n"; continue ;;
  esac

  [ -x "$WORK/$n.bin" ] || {
    printf 'generated binary missing\n' > "$LOGS/$n.reason"
    row ERROR "$n"; continue
  }

  ( cd "$REPO" && timeout "$RUN_TIMEOUT" "$RUBY" "$f" ) \
    >"$REF_OUT" 2>"$REF_ERR" </dev/null
  r=$?
  ( cd "$REPO" && timeout "$RUN_TIMEOUT" "$WORK/$n.bin" ) \
    >"$GOT_OUT" 2>"$GOT_ERR" </dev/null
  c=$?

  reason=""
  if [ "$r" -eq 124 ] || [ "$r" -eq 137 ]; then
    v=HANG; reason="reference timed out after ${RUN_TIMEOUT}s"
  elif [ "$c" -eq 124 ] || [ "$c" -eq 137 ]; then
    v=HANG; reason="generated binary timed out after ${RUN_TIMEOUT}s"
  elif [ "$r" -ge 128 ] || [ "$c" -ge 128 ]; then
    v=CRASH; reason="signal exit: ruby=$r crystal=$c"
  elif [ "$r" -eq 125 ] || [ "$r" -eq 126 ] || [ "$r" -eq 127 ]; then
    v=ERROR; reason="reference could not run: exit $r"
  elif [ "$c" -eq 125 ] || [ "$c" -eq 126 ] || [ "$c" -eq 127 ]; then
    v=ERROR; reason="generated binary could not run: exit $c"
  elif ! cmp -s "$REF_OUT" "$GOT_OUT"; then
    v=DIFF; reason="stdout differs"
    { diff -u "$REF_OUT" "$GOT_OUT" || true; } > "$LOGS/$n.diff"
  elif [ "$r" -ne "$c" ]; then
    v=EXITDIFF; reason="stdout matches; exit ruby=$r crystal=$c"
  elif [ "$CHECK_STDERR" = 1 ] && ! cmp -s "$REF_ERR" "$GOT_ERR"; then
    v=STDERRDIFF; reason="stdout and exit match; stderr differs"
    { diff -u "$REF_ERR" "$GOT_ERR" || true; } > "$LOGS/$n.stderr.diff"
  else
    v=PASS
  fi

  if [ "$v" = PASS ]; then
    row PASS "$n"
  else
    printf '%s\n' "$reason" > "$LOGS/$n.reason"
    cp "$REF_OUT" "$LOGS/$n.ref.out"; cp "$GOT_OUT" "$LOGS/$n.got.out"
    cp "$REF_ERR" "$LOGS/$n.ref.err"; cp "$GOT_ERR" "$LOGS/$n.got.err"
    row "$v" "$n"
  fi
done 3< "$NORM_LIST"

echo "--- status counts ---"
awk '{c[$1]++} END {for (k in c) printf "%-11s %d\n", k, c[k]}' "$OUT/results.txt" | sort
echo "programs: $(wc -l < "$NORM_LIST")"
echo "results:  $(wc -l < "$OUT/results.txt")"
