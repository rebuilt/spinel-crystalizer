# Project instructions

Spinel is an AOT Ruby compiler. The default backend emits C; this repository
also carries an experimental Crystal backend (`--target crystal`). The
authoritative contribution rules are in `CONTRIBUTING.md`; the Crystal backend's
design, history, and ceilings are in `docs/internals/crystal-backend.md`.

## Build and test

```sh
make -j"$(nproc)" bin/spinel      # always the first step after a source change
make test                         # C/Spinel corpus; run when shared code changes
make gate                         # full upstream gate; not per-iteration
```

Crystal backend, cheap to expensive:

```sh
bash scripts/crystal_status.sh                     # verdict ledger: measured vs claimed, trend
bash scripts/crystal_status.sh --check             # bookkeeping gate: shape + freshness, exit 3
bash scripts/crystal_reject_test.sh                # honesty gate, no Crystal needed
bash scripts/crystal_emission_manifest.sh check    # every emitted .cr hash
bash scripts/crystal_diff_inventory.sh             # one disposition per DIFF
bash scripts/crystal_difference_test.sh --jobs "$(nproc)"  # AGREE/REFUSE/DIVERGE ledger
bash scripts/crystal_agent_gate.sh                 # all of the above + build
bash scripts/crystal_agent_gate.sh --fast          # all except the difference ledger
```

Full corpus (tens of minutes, run by the loop driver, not per change):

```sh
bash scripts/crystal_corpus_list.sh > /tmp/corpus.txt
bash scripts/crystal_corpus.sh /tmp/corpus.txt /tmp/corpus 16
bash scripts/crystal_corpus_gate.sh /tmp/corpus/results.txt
```

Delta corpus (same release oracle, but reuses the verdict for programs whose
emitted `.cr` and test source are unchanged):

```sh
bash scripts/crystal_corpus_delta.sh --full /tmp/corpus-a 16             # seed
bash scripts/crystal_corpus_delta.sh --prev /tmp/corpus-a /tmp/corpus-b 16
bash scripts/crystal_corpus_delta.sh --prev /tmp/corpus-a --rerun test_foo /tmp/corpus-c 16
```

## Crystal backend rules

- `PASS` means byte-identical stdout and matching exit status against CRuby.
  Anything less is `DIFF`, `EXITDIFF`, `BUILDFAIL`, `REFUSED`, or worse.
- A construct outside the supported subset is a hard refusal that names the
  construct. Never emit a placeholder that fails later in `crystal build`.
- A change may add PASSes and may turn a DIFF/BUILDFAIL into a named refusal. It
  may never stop a baselined PASS from passing.
- After an intentional emission change, regenerate
  `test/crystal_emission_manifest.txt` and review the diff.
- Re-baseline `test/crystal_corpus_baseline.txt` from a complete corpus run: a
  delta run qualifies (its cache key includes the toolchain fingerprint), and a
  full run is mandatory at least weekly. Keep `.agent-loop/STATE.md`'s
  machine-readable `claim:` line in step — `scripts/crystal_status.sh --check`
  fails on a stale ledger, an unclassified DIFF, or a missing claim line.
- New DIFFs need a row in `test/crystal_diff_inventory.tsv`; fixable ones are
  work, structural/environmental ones need a written reason.
- `test/*.expected` is CRuby's answer. Do not edit it to agree with the emitter.

## Autonomous loop

The `crystalizer` agent runs the loop described in `.agent-loop/GOAL.md`. Its
handoff state is `.agent-loop/STATE.md`; blocked items live in
`.agent-loop/BLOCKERS.md`; experiment notes in `.agent-loop/experiments/`;
adoption debt in `.agent-loop/ADOPT` (the driver writes it, the next turn
re-baselines and removes it).
The driver is `scripts/agent_loop.sh`. While it runs, it is the only writer:
do not edit `src/codegen_crystal.c` or `src/crystal_runtime.h` from another
session. Put `.agent-loop/STOP` in place for a graceful stop.
The driver starts a fresh opencode session per iteration and opens each turn
with a small HANDOFF block: the `STATE.md` `## NEXT` item, the last gate/corpus
verdict, and the exact file ranges worth reading. `STATE.md` is therefore a
short live file; the per-iteration status history is in
`.agent-loop/state-archive.md`.

