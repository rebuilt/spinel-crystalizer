#!/usr/bin/env bash
# Delta corpus runner for the Crystal backend.
#
# The full corpus rebuilds ~1,350 programs with `crystal build --release`, each
# with its own cold CRYSTAL_CACHE_DIR, at ~15 s per build. Most of those builds
# are re-verifying programs whose emitted Crystal did not change since the last
# run. This runner reuses the previous verdict for exactly those programs and
# rebuilds only the rest.
#
# The cache key is (emitted .cr bytes, test file bytes, toolchain/environment).
# A verdict is therefore only reused when the thing that produced it is
# provably identical. The output is still a full corpus results file, so
# scripts/crystal_corpus_gate.sh and scripts/crystal_diff_inventory.sh are
# unchanged, and the committed baseline stays a release baseline.
#
# Design: docs/internals/crystal-corpus-delta.md
#
# Usage:
#   crystal_corpus_delta.sh --full [--rerun KEY]... <outdir> [jobs]
#   crystal_corpus_delta.sh --prev <prev-run-dir> [--rerun KEY]... <outdir> [jobs]
#
# Environment:
#   CRYSTAL                  crystal executable (default: crystal)
#   RUBY                     ruby executable (default: ruby)
#   SPINEL                   spinel executable (default: bin/spinel)
#   JOBS                     parallel builds/emits (default: 16)
#   CRYSTAL_CORPUS_LIST      corpus list file (default: scripts/crystal_corpus_list.sh)
#   CRYSTAL_CORPUS_STDERR    require stderr equality too (as crystal_corpus.sh)
#   CRYSTAL_CORPUS_BUILD_TIMEOUT
#   CRYSTAL_CORPUS_RUN_TIMEOUT
#
# Exit codes: 0 success; 2 usage/harness error; 3 merge validation failed.
# Status counts never determine the exit code.
set -u

cd "$(git rev-parse --show-toplevel)" || exit 1
REPO=$PWD

usage() { awk 'NR>1 { if (/^#/) print; else exit }' "$0"; }

die() { echo "crystal-corpus-delta: $*" >&2; exit 2; }
say() { printf 'crystal-corpus-delta: %s\n' "$*"; }

MODE=""
PREV=""
FORCED=()
while [ $# -gt 0 ]; do
  case "$1" in
    --full)
      [ "$MODE" = prev ] && die "--full and --prev are mutually exclusive"
      MODE=full; shift ;;
    --prev)
      [ "$MODE" = full ] && die "--full and --prev are mutually exclusive"
      [ $# -ge 2 ] || die "--prev needs a directory"
      MODE=prev; PREV=$2; shift 2 ;;
    --rerun)
      [ $# -ge 2 ] || die "--rerun needs a key"
      FORCED+=("$2"); shift 2 ;;
    -h|--help)
      usage; exit 0 ;;
    --*)
      die "unknown option: $1" ;;
    *)
      break ;;
  esac
done

[ -n "$MODE" ] || { usage >&2; exit 2; }
[ $# -ge 1 ] || { usage >&2; exit 2; }
OUT=$1
JOBS=${2:-16}
[ -n "$OUT" ] || { usage >&2; exit 2; }
[ "$MODE" = prev ] && [ ! -d "$PREV" ] && die "no such previous run dir: $PREV"
[ "$MODE" = prev ] && [ "$(cd "$PREV" && pwd)" = "$(mkdir -p "$OUT" && cd "$OUT" && pwd)" ] \
  && die "outdir must differ from the previous run dir"

mkdir -p "$OUT" || exit 2
# A *completed* run is the thing not to clobber. The driver pre-creates the
# archive directory (and earlier versions left a log there), so requiring the
# directory itself to be empty made every delta run die with "outdir is not
# empty" once a caller had created it.
[ ! -e "$OUT/results.txt" ] || die "outdir already holds a run: $OUT/results.txt"

SPINEL="${SPINEL:-$REPO/bin/spinel}"
CRYSTAL="${CRYSTAL:-crystal}"
RUBY="${RUBY:-ruby}"
BUILD_TIMEOUT="${CRYSTAL_CORPUS_BUILD_TIMEOUT:-300}"
RUN_TIMEOUT="${CRYSTAL_CORPUS_RUN_TIMEOUT:-30}"
CHECK_STDERR="${CRYSTAL_CORPUS_STDERR:-0}"

[ -x "$SPINEL" ] || die "spinel not built: $SPINEL"
command -v "$CRYSTAL" >/dev/null 2>&1 || die "'$CRYSTAL' not found"
command -v "$RUBY" >/dev/null 2>&1 || die "'$RUBY' not found"
command -v timeout >/dev/null 2>&1 || die "'timeout' not found"

if command -v sha256sum >/dev/null 2>&1; then
  hash_file() { sha256sum "$1" | awk '{print $1}'; }
elif command -v shasum >/dev/null 2>&1; then
  hash_file() { shasum -a 256 "$1" | awk '{print $1}'; }
else
  die "neither 'sha256sum' nor 'shasum' found"
fi

count_lines() { wc -l < "$1" | tr -d ' '; }

# The corpus key, byte-for-byte the mapping crystal_corpus.sh uses. It must
# match, because the delta runner reads <workdir>/work/<key>.cr and
# <workdir>/logs/<key>.* from the runner's output.
crystal_key() {
  local f="$1" r
  r="${f#"$REPO"/}"
  r="${r#./}"
  printf '%s' "$r" | tr '/' '_' | sed 's/\.rb$//'
}

reusable_status() {
  case "$1" in
    PASS|DIFF|EXITDIFF|STDERRDIFF|REFUSED|BUILDFAIL) return 0 ;;
    *) return 1 ;;
  esac
}

valid_status() {
  case "$1" in
    PASS|DIFF|EXITDIFF|STDERRDIFF|HANG|CRASH|BUILDFAIL|BUILDTIMEOUT|REFUSED|ERROR) return 0 ;;
    *) return 1 ;;
  esac
}

WORK=$(mktemp -d "${TMPDIR:-/tmp}/spinel-corpus-delta.XXXXXX") || exit 2
trap 'rm -rf "$WORK"' EXIT

# --- 1. current list ---------------------------------------------------------

if [ -n "${CRYSTAL_CORPUS_LIST:-}" ]; then
  LIST_SRC="$CRYSTAL_CORPUS_LIST"
else
  scripts/crystal_corpus_list.sh > "$WORK/list.raw" || exit 2
  LIST_SRC="$WORK/list.raw"
fi
[ -f "$LIST_SRC" ] || die "no such list: $LIST_SRC"
grep -v '^[[:space:]]*$' "$LIST_SRC" | sort -u > "$OUT/list.txt"
N=$(count_lines "$OUT/list.txt")
[ "$N" -gt 0 ] || die "empty corpus list"

# --- 2. emit and hash --------------------------------------------------------
# Emission is the floor: it always happens, it is parallel, and it invokes no
# Crystal compiler. The manifest is the same one the per-turn gate checks.

CRYSTAL_CORPUS_LIST="$OUT/list.txt" JOBS="$JOBS" SPINEL="$SPINEL" \
  bash scripts/crystal_emission_manifest.sh generate "$OUT/emit.tsv" \
  || die "emission-manifest pass failed"

declare -A EMIT
while IFS=$'\t' read -r h k; do
  case "$h" in '#'*|'') continue ;; esac
  [ -n "$k" ] && EMIT["$k"]="$h"
done < "$OUT/emit.tsv"

# --- 3. oracle hashes --------------------------------------------------------

# Hash the oracle files in batches. A fork per file (7,939 of them) is the
# second-largest cost of a no-op delta after the emission pass.
if command -v sha256sum >/dev/null 2>&1; then
  HASH_CMD=(sha256sum)
else
  HASH_CMD=(shasum -a 256)
fi

while IFS= read -r f; do
  [ -f "$f" ] || die "no such corpus file: $f"
done < "$OUT/list.txt"

xargs -n 200 "${HASH_CMD[@]}" < "$OUT/list.txt" > "$WORK/ref-hashes" 2> "$WORK/ref-hashes.err" \
  || die "hashing the oracle files failed; see $WORK/ref-hashes.err"

declare -A REF_HASH
while read -r h p; do
  [ -n "$p" ] && REF_HASH["$p"]="$h"
done < "$WORK/ref-hashes"

: > "$OUT/keys.tsv"
while IFS= read -r f; do
  key=$(crystal_key "$f")
  printf '%s\t%s\t%s\n' "$key" "$f" "${REF_HASH[$f]:-}" >> "$OUT/keys.tsv"
done < "$OUT/list.txt"

# --- 4. provenance -----------------------------------------------------------
# A run's HEAD is what makes "emitter commits since this measurement" exact
# instead of wall-clock guesswork. It is deliberately NOT a field of env.txt:
# that file is hashed into the delta cache key, so adding one would invalidate
# every previous run and force a full rebuild for a bookkeeping field.
RUN_HEAD=$(git rev-parse HEAD 2>/dev/null || echo -)
RUN_DIRTY=$(git status --porcelain --untracked-files=no 2>/dev/null | wc -l | tr -d ' ')
[ -n "$RUN_DIRTY" ] || RUN_DIRTY=0

# --- 4b. environment fingerprint ---------------------------------------------

{
  echo "format=1"
  printf 'crystal_version=%s\n' "$("$CRYSTAL" --version 2>/dev/null | head -1)"
  printf 'crystal_path=%s\n' "$(command -v "$CRYSTAL")"
  printf 'ruby_version=%s\n' "$("$RUBY" -v 2>/dev/null | head -1)"
  printf 'uname=%s\n' "$(uname -sm)"
  printf 'lang=%s\n' "${LANG:--}"
  printf 'lc_all=%s\n' "${LC_ALL:--}"
  printf 'tz=%s\n' "${TZ:--}"
  printf 'stderr=%s\n' "$CHECK_STDERR"
  printf 'build_cmd=crystal build --release -o BIN SRC\n'
  printf 'build_timeout=%s\n' "$BUILD_TIMEOUT"
  printf 'run_timeout=%s\n' "$RUN_TIMEOUT"
  printf 'corpus_script_sha=%s\n' "$(hash_file scripts/crystal_corpus.sh)"
} > "$OUT/env.txt"
ENV_FP=$(hash_file "$OUT/env.txt")

# --- 5. validate the previous run -------------------------------------------

PREV_VALID=0
FULL_REASON=full
if [ "$MODE" = prev ]; then
  if [ ! -f "$PREV/env.txt" ] || [ ! -f "$PREV/meta.tsv" ] || [ ! -f "$PREV/results.txt" ]; then
    FULL_REASON=prev-incomplete
    say "previous run is incomplete; doing a full run"
  elif [ "$(hash_file "$PREV/env.txt")" != "$ENV_FP" ]; then
    FULL_REASON=env-changed
    say "environment changed since the previous run; doing a full run"
  else
    PREV_VALID=1
  fi
fi

declare -A P_EMIT P_REF P_STATUS P_RESULT
if [ "$PREV_VALID" = 1 ]; then
  bad=0
  while IFS=$'\t' read -r k e r s; do
    case "$k" in '#'*|'') continue ;; esac
    if [ -z "$k" ] || [ -z "$e" ] || [ -z "$r" ] || [ -z "$s" ]; then
      bad=1; continue
    fi
    P_EMIT["$k"]="$e"; P_REF["$k"]="$r"; P_STATUS["$k"]="$s"
  done < "$PREV/meta.tsv"
  while read -r s k; do
    [ -n "$k" ] || continue
    P_RESULT["$k"]="$s"
  done < "$PREV/results.txt"

  for k in "${!P_STATUS[@]}"; do
    [ "${P_RESULT[$k]:-__MISSING__}" = "${P_STATUS[$k]}" ] || bad=1
  done
  for k in "${!P_RESULT[@]}"; do
    [ -n "${P_STATUS[$k]+x}" ] || bad=1
  done

  if [ "$bad" -ne 0 ]; then
    PREV_VALID=0
    FULL_REASON=prev-invalid
    say "previous run failed validation; doing a full run"
  fi
fi

# --- 6. partition ------------------------------------------------------------

declare -A DECISION REASON FORCE
for k in "${FORCED[@]}"; do FORCE["$k"]=1; done

: > "$OUT/partition.tsv"
: > "$OUT/run-list.txt"
while IFS=$'\t' read -r key path ref; do
  [ -n "$key" ] || continue
  decision=run
  reason=$FULL_REASON
  if [ "$MODE" = prev ] && [ "$PREV_VALID" = 1 ]; then
    if [ -z "${P_STATUS[$key]+x}" ]; then
      reason=missing-meta
    elif [ "${P_EMIT[$key]}" != "${EMIT[$key]:-}" ]; then
      reason=emit-changed
    elif [ "${P_REF[$key]}" != "$ref" ]; then
      reason=ref-changed
    elif ! reusable_status "${P_STATUS[$key]}"; then
      reason=retry-unsafe
    elif [ -n "${FORCE[$key]+x}" ]; then
      reason=forced
    else
      decision=reuse
      reason=unchanged
    fi
  fi
  DECISION["$key"]=$decision
  REASON["$key"]=$reason
  printf '%s\t%s\t%s\n' "$key" "$decision" "$reason" >> "$OUT/partition.tsv"
  [ "$decision" = run ] && printf '%s\n' "$path" >> "$OUT/run-list.txt"
done < "$OUT/keys.tsv"

REUSED=$(awk -F'\t' '$2=="reuse"' "$OUT/partition.tsv" | wc -l | tr -d ' ')
RAN=$(count_lines "$OUT/run-list.txt")
say "list $N: reuse $REUSED, run $RAN"

# --- 7. run the changed programs --------------------------------------------

declare -A NEW
if [ "$RAN" -gt 0 ]; then
  say "building $RAN program(s) in release mode..."
  RUBY="$RUBY" CRYSTAL="$CRYSTAL" SPINEL="$SPINEL" \
    CRYSTAL_CORPUS_STDERR="$CHECK_STDERR" \
    CRYSTAL_CORPUS_BUILD_TIMEOUT="$BUILD_TIMEOUT" \
    CRYSTAL_CORPUS_RUN_TIMEOUT="$RUN_TIMEOUT" \
    bash scripts/crystal_corpus.sh "$OUT/run-list.txt" "$WORK/corpus" "$JOBS" \
    > "$OUT/delta-run.log" 2>&1
  rc=$?
  if [ "$rc" -ne 0 ] || [ ! -f "$WORK/corpus/results.txt" ]; then
    echo "crystal-corpus-delta: delta corpus failed (rc=$rc); see $OUT/delta-run.log" >&2
    tail -n 20 "$OUT/delta-run.log" >&2
    exit 2
  fi
  while read -r s k; do
    [ -n "$k" ] && NEW["$k"]="$s"
  done < "$WORK/corpus/results.txt"
else
  say "nothing changed; no Crystal builds"
fi

# --- 8. merge artifacts and results -----------------------------------------

copy_run_artifacts() {
  local key=$1 f found=0
  rm -f "$OUT/logs/$key".* "$OUT/work/$key.cr"
  for f in "$WORK/corpus/logs/$key".*; do
    [ -e "$f" ] || continue
    cp -a "$f" "$OUT/logs/" || return 1
    found=1
  done
  [ "$found" = 1 ] || return 1
  if [ -f "$WORK/corpus/work/$key.cr" ]; then
    cp -a "$WORK/corpus/work/$key.cr" "$OUT/work/" || return 1
  fi
  return 0
}

mkdir -p "$OUT/logs" "$OUT/work"
bulk_artifacts=0
if [ "$MODE" = prev ] && [ "$PREV_VALID" = 1 ]; then
  # One whole-tree hardlink instead of two forks per program. rm below only
  # unlinks this directory's name, so the previous archive's inodes survive.
  cp -al "$PREV/logs/." "$OUT/logs/" 2>/dev/null || cp -a "$PREV/logs/." "$OUT/logs/" 2>/dev/null || true
  cp -al "$PREV/work/." "$OUT/work/" 2>/dev/null || cp -a "$PREV/work/." "$OUT/work/" 2>/dev/null || true
else
  # A full run has no previous tree to inherit; copy the fresh one once.
  [ -d "$WORK/corpus/logs" ] && { cp -a "$WORK/corpus/logs/." "$OUT/logs/" 2>/dev/null || true; }
  [ -d "$WORK/corpus/work" ] && { cp -a "$WORK/corpus/work/." "$OUT/work/" 2>/dev/null || true; }
  bulk_artifacts=1
fi

printf '# key\temit\tref\tstatus\n' > "$OUT/meta.tsv"
bad=0
while IFS=$'\t' read -r key path ref; do
  [ -n "$key" ] || continue
  if [ "${DECISION[$key]}" = reuse ]; then
    st=${P_STATUS[$key]}
  else
    st=${NEW[$key]:-}
    if [ -z "$st" ]; then
      echo "crystal-corpus-delta: no result for $key" >&2
      bad=1
      continue
    fi
    if [ "$bulk_artifacts" = 0 ]; then
      copy_run_artifacts "$key" || bad=1
    fi
  fi
  printf '%-11s %s\n' "$st" "$key" >> "$OUT/results.txt"
  printf '%s\t%s\t%s\t%s\n' "$key" "${EMIT[$key]:-}" "$ref" "$st" >> "$OUT/meta.tsv"
done < "$OUT/keys.tsv"

# --- 9. validate the merge ---------------------------------------------------

n_list=$(count_lines "$OUT/list.txt")
n_res=$(count_lines "$OUT/results.txt")
if [ "$n_list" != "$n_res" ]; then
  echo "crystal-corpus-delta: results has $n_res rows, list has $n_list" >&2
  bad=1
fi

awk '{print $2}' "$OUT/results.txt" | sort -u > "$WORK/result.keys"
awk '{print $1}' "$OUT/keys.tsv" | sort -u > "$WORK/list.keys"
if ! cmp -s "$WORK/result.keys" "$WORK/list.keys"; then
  echo "crystal-corpus-delta: result key set differs from the corpus list" >&2
  comm -3 "$WORK/result.keys" "$WORK/list.keys" | head -20 >&2
  bad=1
fi

awk '{print $1}' "$OUT/results.txt" | sort -u > "$WORK/statuses"
while read -r s; do
  [ -n "$s" ] || continue
  if ! valid_status "$s"; then
    echo "crystal-corpus-delta: unknown status $s" >&2
    bad=1
  fi
done < "$WORK/statuses"

if [ "$RAN" -gt 0 ]; then
  n_new=$(count_lines "$WORK/corpus/results.txt")
  if [ "$RAN" != "$n_new" ]; then
    echo "crystal-corpus-delta: ran $RAN but got $n_new result rows" >&2
    bad=1
  fi
fi

# The manifest pass and the corpus pass must agree on the emitted bytes. If they
# do not, the emitter is nondeterministic and the cache premise is false.
while IFS=$'\t' read -r key path ref; do
  [ "${DECISION[$key]}" = run ] || continue
  e=${EMIT[$key]:-}
  if [ "$e" = "-" ]; then
    if [ "${NEW[$key]:-}" != REFUSED ]; then
      echo "crystal-corpus-delta: $key was refused by the manifest but not by the runner" >&2
      bad=1
    fi
  else
    f="$WORK/corpus/work/$key.cr"
    if [ ! -f "$f" ]; then
      echo "crystal-corpus-delta: no emitted file for $key" >&2
      bad=1
    elif [ "$(hash_file "$f")" != "$e" ]; then
      echo "crystal-corpus-delta: emitter is nondeterministic for $key" >&2
      bad=1
    fi
  fi
done < "$OUT/keys.tsv"

if [ "$bad" -ne 0 ]; then
  echo "crystal-corpus-delta: merge validation FAILED" >&2
  exit 3
fi

# --- 10. summary -------------------------------------------------------------

echo
if [ "$MODE" = prev ] && [ "$PREV_VALID" = 1 ]; then EFFECTIVE_MODE=delta; else EFFECTIVE_MODE=full; fi
say "$EFFECTIVE_MODE run into $OUT"
say "  reused $REUSED, ran $RAN"
if [ "$RAN" -gt 0 ]; then
  awk -F'\t' '$2=="run"{c[$3]++} END{for (k in c) printf "    %-14s %d\n", k, c[k]}' \
    "$OUT/partition.tsv" | sort
fi
awk '{c[$1]++} END{for (k in c) printf "    %-12s %d\n", k, c[k]}' "$OUT/results.txt" | sort
say "next: scripts/crystal_corpus_gate.sh $OUT/results.txt"
{
  printf 'kind=%s\n' "$EFFECTIVE_MODE"
  printf 'head=%s\n' "$RUN_HEAD"
  printf 'dirty=%s\n' "$RUN_DIRTY"
  printf 'finished=%s\n' "$(date -Iseconds)"
} > "$OUT/provenance.tsv"
printf 'complete\n' > "$OUT/COMPLETE"
exit 0
