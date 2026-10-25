#!/usr/bin/env bash
# Emission manifest for the Crystal backend.
#
# The corpus gate answers "did a program change status?" It cannot see a change
# that leaves PASS/DIFF/BUILDFAIL alone while rewriting the emitted Crystal.
# That is exactly how a backend can regress quietly: a helper, a type mapping,
# or a pinning rule changes for every program, the statuses happen to stay the
# same, and nobody notices until a later rung exercises the new spelling.
#
# This tool hashes the emitted Crystal for every corpus program. A refusal is
# recorded as `-`, so a program moving from emitted to refused (or back) is a
# manifest change too.
#
# Usage:
#   crystal_emission_manifest.sh generate [manifest]
#   crystal_emission_manifest.sh check    [manifest]
#
# Default manifest: test/crystal_emission_manifest.txt
#
# Environment:
#   SPINEL                 spinel executable (default bin/spinel)
#   CRYSTAL_CORPUS_LIST    corpus list file (default scripts/crystal_corpus_list.sh)
#   JOBS                   parallel emitter processes (default 16)
#
# `generate` rewrites the manifest; `check` regenerates it in a temp directory
# and reports CHANGED / NEW-EMIT / NOW-REFUSED / NEW / MISSING rows. It exits
# non-zero on any difference, so CI can require the manifest to be updated with
# the emitter change that moved it.
set -u
cd "$(git rev-parse --show-toplevel)" || exit 1

CMD="${1:-check}"
MANIFEST="${2:-test/crystal_emission_manifest.txt}"
SPINEL="${SPINEL:-$PWD/bin/spinel}"
JOBS="${JOBS:-16}"

[ -x "$SPINEL" ] || { echo "crystal-emission-manifest: spinel not built: $SPINEL" >&2; exit 2; }
if command -v sha256sum >/dev/null 2>&1; then
  hash_file() { sha256sum "$1" | awk '{print $1}'; }
elif command -v shasum >/dev/null 2>&1; then
  hash_file() { shasum -a 256 "$1" | awk '{print $1}'; }
else
  echo "crystal-emission-manifest: neither 'sha256sum' nor 'shasum' found" >&2
  exit 2
fi
export -f hash_file

tmp=$(mktemp -d /tmp/spinel-crystal-emission.XXXXXX)
trap 'rm -rf "$tmp"' EXIT

if [ -n "${CRYSTAL_CORPUS_LIST:-}" ]; then
  LIST="$CRYSTAL_CORPUS_LIST"
else
  LIST="$tmp/corpus-list.txt"
  scripts/crystal_corpus_list.sh > "$LIST" || exit 2
fi
[ -f "$LIST" ] || { echo "crystal-emission-manifest: no such list: $LIST" >&2; exit 2; }
grep -v '^[[:space:]]*$' "$LIST" | sort -u > "$tmp/list"

# One emitter per program, each with its own output file (no races). The hash is
# over the bytes spinel wrote, not a stripped command substitution.
export SPINEL
if ! xargs -P "$JOBS" -I{} bash -c '
  f="$1"; out="$2"
  n=$(printf "%s" "$f" | tr "/" "_" | sed "s/\.rb$//")
  cr="$out/$n.cr"
  if "$SPINEL" --target crystal "$f" -S >"$cr" 2>"$out/$n.err"; then
    h=$(hash_file "$cr")
    printf "%s\t%s\n" "$h" "$n"
  else
    printf -- "-\t%s\n" "$n"
  fi
' _ {} "$tmp" < "$tmp/list" > "$tmp/raw"; then
  echo "crystal-emission-manifest: emitter invocation failed" >&2
  exit 2
fi

{
  printf '# crystal emission manifest: sha256 of emitted Crystal; - = refused\n'
  LC_ALL=C sort -k2,2 "$tmp/raw"
} > "$tmp/manifest"

n=$(wc -l < "$tmp/list")
emitted=$(awk -F'\t' '$1 !~ /^#/ && $1 != "-" { n++ } END { print n+0 }' "$tmp/manifest")
refused=$((n - emitted))

case "$CMD" in
  generate)
    mkdir -p "$(dirname "$MANIFEST")"
    cp "$tmp/manifest" "$MANIFEST"
    echo "crystal-emission-manifest: wrote $MANIFEST ($n programs, $emitted emitted, $refused refused)"
    ;;
  check)
    [ -f "$MANIFEST" ] || { echo "crystal-emission-manifest: no such manifest: $MANIFEST" >&2; exit 2; }
    if awk -F'\t' '
      NR == FNR {
        if ($1 !~ /^#/ && NF >= 2) old[$2] = $1
        next
      }
      $1 !~ /^#/ && NF >= 2 { new[$2] = $1 }
      END {
        bad = 0
        for (k in old) {
          if (!(k in new)) {
            printf "MISSING      %s\n", k
            bad = 1
          } else if (old[k] != new[k]) {
            if (old[k] == "-") {
              printf "NEW-EMIT     %s\n", k
            } else if (new[k] == "-") {
              printf "NOW-REFUSED  %s\n", k
            } else {
              printf "CHANGED      %s  %s -> %s\n", k, old[k], new[k]
            }
            bad = 1
          }
        }
        for (k in new) if (!(k in old)) { printf "NEW          %s\n", k; bad = 1 }
        exit bad
      }
    ' "$MANIFEST" "$tmp/manifest" > "$tmp/diff"; then
      echo "crystal-emission-manifest: PASS ($n programs, $emitted emitted, $refused refused)"
      exit 0
    fi
    echo "crystal-emission-manifest: FAIL (emission differs from $MANIFEST)" >&2
    sed 's/^/  /' "$tmp/diff" | head -100 >&2
    if [ "$(wc -l < "$tmp/diff")" -gt 100 ]; then
      echo "  ... $(($(wc -l < "$tmp/diff") - 100)) more" >&2
    fi
    echo "crystal-emission-manifest: run 'scripts/crystal_emission_manifest.sh generate' after reviewing the change" >&2
    exit 1
    ;;
  *)
    echo "usage: crystal_emission_manifest.sh {generate|check} [manifest]" >&2
    exit 2
    ;;
esac
