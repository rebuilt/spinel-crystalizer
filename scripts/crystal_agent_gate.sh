#!/usr/bin/env bash
# Fast gate for the autonomous Crystal-backend loop.
#
# This is the one command an iteration runs before it may commit. It is the
# cheap half of the contract in .agent-loop/GOAL.md:
#
#   build -> honesty gate -> emission manifest -> DIFF inventory -> difference ledger
#   (the ledger runs --jobs N, so this is minutes rather than half an hour)
#
# It deliberately does NOT run the 7,939-program corpus; the loop driver owns
# that (scripts/agent_loop.sh) and archives its results under .agent-loop/corpus.
#
# Usage:
#   bash scripts/crystal_agent_gate.sh          # full: includes the parallel ledger
#   bash scripts/crystal_agent_gate.sh --fast   # skips the difference ledger
#
# Exit status is 0 only when every step that ran passed.
set -u

cd "$(git rev-parse --show-toplevel)" || exit 1

FAST=0
case "${1:-}" in
  --fast) FAST=1 ;;
  "") ;;
  *) echo "usage: crystal_agent_gate.sh [--fast]" >&2; exit 2 ;;
esac

JOBS="${JOBS:-$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 4)}"
# The ledger runs one crystal build per AGREE/DIVERGE case. Cap by available
# memory for the same reason the corpus driver does; a busy host otherwise turns
# parallel builds into OOM kills.
if [ -r /proc/meminfo ]; then
  avail_mb=$(awk '/MemAvailable/{print int($2/1024)}' /proc/meminfo)
  mem_jobs=$((avail_mb / 1024))
  [ "$mem_jobs" -lt 1 ] && mem_jobs=1
  [ "$mem_jobs" -lt "$JOBS" ] && JOBS=$mem_jobs
fi
fail=0

run() {
  local label="$1"; shift
  printf '\n== %s\n' "$label"
  if "$@"; then
    printf 'ok: %s\n' "$label"
  else
    printf 'GATE FAIL: %s\n' "$label" >&2
    fail=1
  fi
}

if ! command -v crystal >/dev/null 2>&1; then
  echo "GATE FAIL: 'crystal' is not on PATH; the backend needs it" >&2
  exit 1
fi

run "build spinel" make -j"$JOBS" bin/spinel
run "refusal gate" bash scripts/crystal_reject_test.sh
run "emission manifest" bash scripts/crystal_emission_manifest.sh check
run "DIFF inventory" bash scripts/crystal_diff_inventory.sh

if [ "$FAST" = 1 ]; then
  echo
  echo "note: --fast skipped scripts/crystal_difference_test.sh (the ledger)"
else
  run "difference ledger" bash scripts/crystal_difference_test.sh --jobs "$JOBS"
fi

if [ "$fail" -ne 0 ]; then
  echo
  echo "GATE: red" >&2
  exit 1
fi

echo
echo "GATE: green"
