# The Crystal corpus delta runner

Status: implemented (2026-10-27).
Code: `scripts/crystal_corpus_delta.sh`.
Driver integration: `scripts/agent_loop.sh` (`archive_corpus`).

## Problem

`scripts/crystal_corpus.sh` rebuilds and reruns all 7,939 programs on every
invocation. Only about 1,350 of them emit (1,346 at the 850-PASS baseline), but
each of those pays a cold
`crystal build --release` with its own `CRYSTAL_CACHE_DIR`, measured at ~15 s on
this machine. At 16 jobs the build phase alone is ~21 minutes, and the serial
CRuby-vs-binary phase adds a few more. The loop driver runs the corpus every 5
turns, so most of the loop's wall-clock is spent re-verifying programs whose
emitted Crystal did not change.

Debug builds are ~3.3x faster (measured 4.5 s vs 15.2 s, same three programs,
fresh caches) but they test a different artifact. The committed baseline is a
release baseline, and release-only differences (inlining, stack depth,
optimization-exposed behaviour) would leave the gate. See "Why not debug" below.

The delta runner keeps `crystal build --release` and the existing PASS oracle
exactly as they are, and skips the work whose inputs are provably unchanged.

## Definition of a verdict

A program's corpus verdict is a function of:

1. the emitted Crystal source (bytes written by `spinel --target crystal -S`);
2. the Crystal compiler and the exact build flags;
3. the Ruby oracle: the interpreter version and the `test/<key>.rb` source;
4. the runtime environment the comparison observes (locale, timezone, stderr
   policy, timeouts);
5. nondeterminism inside the program itself.

The first four are captured by a cache key. The fifth cannot be captured, and is
handled by the reuse policy below.

## Cache key

For a corpus key `k` (the `crystal_key` mapping used by `crystal_corpus.sh`:
`test/foo.rb` → `test_foo`):

```
emit_sha(k) = sha256 of the emitted .cr, or "-" if spinel refused
ref_sha(k)  = sha256 of the list entry that produced k (test/<name>.rb today)
env_fp      = sha256 of the environment block (below)
```

A program may be reused iff all three match a previous run:

```
prev.env_fp == current env_fp
prev.meta[k].emit == current emit_sha(k)
prev.meta[k].ref  == current ref_sha(k)
prev.meta[k].status is reusable (see below)
```

`emit_sha` is produced by the existing
`scripts/crystal_emission_manifest.sh generate <file>` (16-way parallel, no
Crystal builds). It is the same hash the committed emission manifest uses, so
the delta runner adds no new emission semantics.

### Environment block (`env.txt`)

Line-oriented `key=value`, versioned, hashed as a whole (order fixed):

```
format=1
crystal_version=<first line of crystal --version>
crystal_path=<command -v crystal>
ruby_version=<ruby -v>
uname=<uname -sm>
lang=<LANG, or "-" when unset>
lc_all=<LC_ALL, or "-" when unset>
tz=<TZ, or "-" when unset>
stderr=<CRYSTAL_CORPUS_STDERR or 0>
build_cmd=crystal build --release -o BIN SRC
build_timeout=<seconds>
run_timeout=<seconds>
corpus_script_sha=<sha256 of scripts/crystal_corpus.sh>
```

A change to any line forces a full run. That is deliberate:

- a Crystal or Ruby bump can move the PASS set without any emitter change;
- `CRYSTAL_CORPUS_STDERR=1` changes the status vocabulary (STDERRDIFF);
- a timeout change can move HANG/BUILDTIMEOUT classifications;
- a change to the comparison logic in `crystal_corpus.sh` invalidates verdicts.

The corpus *list* is intentionally not in `env_fp`: adding or removing a program
must not invalidate the other programs. The merged result is validated against
the current list instead (Algorithm, step 10).

## Reuse policy

Reusable statuses:

```
PASS  DIFF  EXITDIFF  STDERRDIFF  REFUSED  BUILDFAIL
```

Never reused, always rebuilt and rerun:

```
HANG  BUILDTIMEOUT  CRASH  ERROR
```

Rationale: the first group is deterministic given the captured inputs. The
second group depends on wall-clock limits, stack limits, or harness failure; a
cached one would cement a flaky result. In particular a stack-overflow CRASH
must be re-observed because stack depth is exactly what differs between build
modes and machines.

`REFUSED` rows are cheap to run (the runner only re-emits; there is no Crystal
build), but reusing them keeps the run list honest and the logs consistent.

Two extra forces:

- `--full` ignores the previous run entirely (used to seed a cache and at
  milestone boundaries).
- `--rerun KEY` (repeatable) forces specific keys to run. This exists so the
  delta runner can be tested and so a human can re-verify a suspicious PASS
  without a full run.

## Algorithm

```
crystal_corpus_delta.sh --full [--rerun KEY]... <outdir> [jobs]
crystal_corpus_delta.sh --prev <prev-run-dir> [--rerun KEY]... <outdir> [jobs]
```

`--full` and `--prev` are mutually exclusive; one is required.

1. **Resolve inputs.** `cd` to the repo root. Build the current list with
   `scripts/crystal_corpus_list.sh` (or `CRYSTAL_CORPUS_LIST`) into
   `<outdir>/list.txt`, normalized with
   `grep -v "^[[:space:]]*$" | sort -u` exactly as `crystal_corpus.sh` does.
   Refuse to start if `SPINEL` is missing or `crystal`/`ruby` are not on PATH.
   `SPINEL` is honoured by both this pass and `crystal_corpus.sh` (the latter
   was pinned to `bin/spinel` until this change), so step 10's hash assertion
   compares like with like.
2. **Emit and hash.** Run
   `scripts/crystal_emission_manifest.sh generate <outdir>/emit.tsv` with
   `JOBS`. This is the only work that always happens, and it is emission-only,
   not a Crystal build. Measured ~60-80 s at 24 jobs for 7,939 programs: the
   time is almost entirely 7,939 `spinel` startups, not hashing. Pass the same `SPINEL` to this pass
   and to `crystal_corpus.sh`; step 10 asserts that the two emissions agree.
3. **Hash the oracle.** For every list entry, `ref_sha = sha256(file)`.
4. **Validate the previous run.** It is usable as a cache only if
   `<prev>/env.txt`, `<prev>/meta.tsv`, and `<prev>/results.txt` exist, the meta
   rows parse, and every meta key has exactly one results row. Any failure, a
   missing `env.txt`, or an `env_fp` mismatch → behave as `--full` and say why.
5. **Partition.** For each current key, in list order:
   - `reuse` if the previous run is valid, `emit_sha`/`ref_sha` match, and the
     status is reusable and not in `--rerun`;
   - `run` otherwise. Record the reason (`new`, `emit-changed`, `ref-changed`,
     `env-changed`, `retry-unsafe`, `forced`, `missing-meta`).
6. **Run the delta.** Write the `run` keys' `.rb` paths to
   `<outdir>/run-list.txt` and invoke
   `scripts/crystal_corpus.sh <outdir>/run-list.txt <workdir> <jobs>` with
   `<workdir>` under `${TMPDIR:-/tmp}`. If `run-list.txt` is empty, skip the
   invocation and leave the workdir empty (no `crystal build` at all).
7. **Merge.** Write `<outdir>/results.txt` in **list order**, one row per
   program, using the exact `crystal_corpus.sh` shape
   (`printf '%-11s %s\n'`). Reused rows come from `<prev>/results.txt`; run rows
   come from `<workdir>/results.txt`.
8. **Merge artifacts.** For each **reused** key, link or copy its
   `logs/<key>.*` and `work/<key>.cr` from `<prev>`; for each **run** key, copy
   them from `<workdir>`. Never hardlink a whole directory and then overwrite
   into it: `cp` truncates the destination inode, which would corrupt the
   previous archive through the link. Link per file and only for reused keys
   (`ln` when both archives are on the same filesystem, `cp -a` otherwise). This
   keeps `crystal_buildfail_survey.sh` and manual DIFF triage working against a
   delta-produced directory.
9. **Write metadata.** `<outdir>/meta.tsv` (one row per key, below),
   `<outdir>/env.txt`, and `<outdir>/partition.tsv`
   (`key<TAB>reuse|run<TAB>reason` for every key). Print the partition
   histogram and the counts:
   `reused N, ran M (new a, emit-changed b, ref-changed c, env-changed d,
   retry-unsafe e, forced f)`.
10. **Validate the merge** (always):
    - every key in the current list appears exactly once in `results.txt`;
    - no key outside the list appears;
    - every status is in the runner's vocabulary;
    - `run` count equals the non-header rows in `<workdir>/results.txt`;
    - for every run key that emitted, `sha256(<workdir>/work/<key>.cr)` equals
      its `emit.tsv` hash. A mismatch means the emitter is nondeterministic
      between the two invocations, which invalidates the cache premise: exit 3.
    A failure is exit 3; the merged file is left in place for diagnosis.
11. **Do not gate.** The delta runner produces results; the caller runs
    `scripts/crystal_corpus_gate.sh` and `scripts/crystal_diff_inventory.sh`.
    Keeping the verdict separate preserves the existing contracts.

## Data formats

### `meta.tsv`

```
# key<TAB>emit<TAB>ref<TAB>status
test_abstract_raise_override_return<TAB>3f2a…<TAB>9c01…<TAB>PASS
test_data_define<TAB>-<TAB>1b7e…<TAB>REFUSED
```

`emit` is `-` for a refused program. The header starts with `#`, matching the
inventory/manifest style. `status` is the verdict that was actually recorded for
this exact `(emit, ref, env_fp)` triple.

### `results.txt`

Byte-identical in shape to `crystal_corpus.sh`: `STATUS` padded to 11 columns,
a space, then the key. One row per program, in list order.

### `env.txt`, `partition.tsv`, `run-list.txt`, `emit.tsv`, `COMPLETE`

Diagnostic inputs. `COMPLETE` is written only after step 10 passes; the driver
will not use a directory without it as a cache (a crashed or failed merge may
leave a partial `results.txt`).

`emit.tsv` is the uncommitted emission snapshot; it is not a replacement for
`test/crystal_emission_manifest.txt` and the runner does not fail when the two
differ (the per-turn gate does that, intentionally).

## CLI and exit codes

```
Usage:
  crystal_corpus_delta.sh --full [--rerun KEY]... <outdir> [jobs]
  crystal_corpus_delta.sh --prev <prev-run-dir> [--rerun KEY]... <outdir> [jobs]

Environment:
  CRYSTAL                  crystal executable (default: crystal)
  RUBY                     ruby executable (default: ruby)
  SPINEL                   spinel executable (default: bin/spinel)
  JOBS                     parallel builds/emits (default: 16)
  CRYSTAL_CORPUS_LIST      corpus list file (default: crystal_corpus_list.sh)
  CRYSTAL_CORPUS_STDERR    as crystal_corpus.sh
  CRYSTAL_CORPUS_BUILD_TIMEOUT
  CRYSTAL_CORPUS_RUN_TIMEOUT
```

Exit codes: `0` success; `2` usage/harness error (missing tool, emission
failure); `3` merge validation failed. Status counts never determine the exit
code.

## Driver integration

`scripts/agent_loop.sh` calls the delta runner from `archive_corpus()`:

```sh
prev=$(previous_corpus_run) || prev=""   # requires results.txt, meta.tsv, env.txt, COMPLETE
full=${LOOP_CORPUS_FULL:-0}
full_every=${LOOP_CORPUS_FULL_EVERY:-20} # 0 = never force by age
corpus_runs=$((corpus_runs + 1))         # seeded from history.tsv at startup

if [ "$full" = 1 ] || [ -z "$prev" ] \
   || { [ "$full_every" -gt 0 ] && [ $((corpus_runs % full_every)) -eq 0 ]; }; then
  bash scripts/crystal_corpus_delta.sh --full "$out" "$CORPUS_JOBS"
else
  bash scripts/crystal_corpus_delta.sh --prev "$prev" "$out" "$CORPUS_JOBS"
fi
bash scripts/crystal_corpus_gate.sh "$out/results.txt"
bash scripts/crystal_diff_inventory.sh "$out/results.txt"
```

Policy:

- The first corpus run is `--full`; it seeds the cache.
- Runs are delta by default.
- `LOOP_CORPUS_FULL_EVERY=20` forces a full run at a regular interval as a
  guard against a cache-key gap. `LOOP_CORPUS_FULL=1` forces one immediately
  (use it before a milestone re-baseline).
- A milestone / baseline re-baseline **must** be preceded by a full run. The
  baseline is the contract; it is not seeded from a delta.

The gate-relevant archive layout (`results.txt`, `logs/`, `work/`) is
unchanged; the run adds `meta.tsv`, `env.txt`, `emit.tsv`, `partition.tsv`, and
`COMPLETE`. So
`history.tsv`, the stall detector, the regression counter, and
`crystal_buildfail_survey.sh` need no change.

## Failure modes and fallbacks

| Failure | Behaviour |
|---|---|
| Previous run dir missing/partial, or no `COMPLETE` | Full run, say which file failed validation |
| `env_fp` mismatch | Full run, name the changed line(s) |
| Emission fails for a program | Recorded as `-` by the manifest pass and `REFUSED` by the corpus runner. The current tooling cannot tell a clean refusal from a `spinel` crash, so it treats both as refused; the per-turn refusal gate is the guard against a regression there |
| `crystal build` crash/timeout | Recorded as `BUILDFAIL`/`BUILDTIMEOUT` by the runner; `BUILDTIMEOUT` and `CRASH` are never reused |
| Parallel builds OOM-killed on a busy host | A killed build is `BUILDTIMEOUT` (exit 137), which looks exactly like a PASS regression. `agent_loop.sh` and `crystal_agent_gate.sh` cap jobs at `MemAvailable / 1 GiB`; the timed-out keys are then re-run at the lower count. Do not re-baseline a run with timeouts |
| Merge key mismatch | Exit 3, leave `results.txt` for inspection |
| Previous run was itself a delta | Reuse chains correctly: meta carries the original `emit`/`ref` hashes forward |
| Emitter nondeterminism | The affected emit hashes change → those keys rerun; step 10's hash assertion catches a mismatch between the manifest pass and the corpus pass |
| Test file edited | `ref_sha` changes → that key runs. (The protocol forbids editing tests, but the cache must not trust that) |
| Crystal/Ruby/env change | `env_fp` changes → full run |
| Debug build mode introduced later | Add the mode to `env.txt`; switching modes forces a full run, so the release baseline is never compared with debug results |

Known, accepted risk: a program whose output is nondeterministic (random seed,
clock, object address) can be reused on the strength of one previous verdict.
The full corpus already has that flakiness; the delta runner neither adds nor
removes it. A full run remains the tie-breaker, and `--rerun KEY` handles a
specific suspicion.

## Validation plan

Run these before wiring the driver:

1. **Seed:** `crystal_corpus_delta.sh --full /tmp/delta-a 16`. Record counts and
   `cmp /tmp/delta-a/results.txt` against a plain `crystal_corpus.sh` run of the
   same tree. They must be byte-identical (list order is deterministic).
2. **No-op delta:** `crystal_corpus_delta.sh --prev /tmp/delta-a /tmp/delta-b 16`.
   Expect `reused = 7,939, ran = 0`, no `crystal build` process started, and
   `cmp /tmp/delta-a/results.txt /tmp/delta-b/results.txt` clean.
3. **One forced key:** `--rerun <key>`. Expect `ran = 1`, the same merged
   results, and exactly one fresh `logs/<key>.status`.
4. **Ref change:** touch one `test/*.rb` in a scratch branch; expect that one
   key to rerun (`ref-changed`).
5. **Emit change:** make a no-op-formatting change in the emitter that alters
   one program's `.cr`; expect that key only (`emit-changed`), and the manifest
   gate to flag the same key.
6. **Env change:** `CRYSTAL_CORPUS_STDERR=1` against the same cache. Expect a
   full run and the reason `env-changed`.
7. **Partial cache:** delete `meta.tsv` from the previous dir. Expect a full run.
8. **Gate compatibility:** `crystal_corpus_gate.sh /tmp/delta-b/results.txt` and
   `crystal_diff_inventory.sh /tmp/delta-b/results.txt` both pass.
9. **Survey compatibility:** `crystal_buildfail_survey.sh /tmp/delta-b` produces
   the same clusters as on a full run.

### Validation performed (2026-10-27)

A 7-program harness (4 PASS, 1 DIFF, 1 REFUSED, plus a temporary probe) was used
to exercise every partition reason before the full-corpus seed:

| Case | Result |
|---|---|
| `--full` seed | run 6/6; PASS 4, DIFF 1, REFUSED 1 |
| no-op delta | reused 6, ran 0; 0.3 s; results `cmp`-identical |
| `--rerun KEY` | reused 5, ran 1, `forced` |
| `CRYSTAL_CORPUS_STDERR=1` | reused 0, ran 6, `env-changed` |
| previous `meta.tsv` removed | reused 0, ran 6, `prev-incomplete` |
| one prev `emit` hash altered | reused 5, ran 1, `emit-changed` |
| `HANG` recorded in prev meta/results | reused 5, ran 1, `retry-unsafe` |
| comment-only test edit | reused 6, ran 1, `ref-changed` |
| key added to the list | reused 6, ran 1, `missing-meta` |
| reused artifacts | logs and `.cr` hardlinked (same inode) |

Full-corpus seed (2026-10-27): 7,939 programs, 1,336 emitted; 918 PASS, 72 DIFF,
2 EXITDIFF, 344 BUILDFAIL, 6,603 REFUSED. The merged `results.txt` is
`cmp`-identical to the loop's last plain full run at the same tree.

No-op delta against that seed: reused 7,939, ran 0, **81 s**, `results.txt`
`cmp`-identical, corpus gate PASS (915 baselined, 0 regressions), DIFF inventory
PASS (72 classified). Reused logs and `.cr` files share inodes with the seed
(hardlinks), so the archive is not duplicated on disk.

## Performance expectations

| Scenario | Full runner | Delta runner |
|---|---|---|
| No emitter change | ~25 min | ~1.5 min (measured 81 s) |
| One emitter family (~20–50 programs) | ~25 min | ~2 min |
| `src/crystal_runtime.h` change (all hashes move) | ~25 min | ~25 min (correctly) |
| Crystal/Ruby version bump | ~25 min | ~25 min (correctly) |

The floor is the emission pass; it is parallel and does not invoke Crystal.
Measured 81 s for a no-op delta over the full list at 24 jobs. Almost all of it
is process startup for 7,939 `spinel` invocations; the batched oracle hashing
and the merge are seconds. Keys in the run list are emitted a second time by
`crystal_corpus.sh`; that is deliberate (it keeps the runner's logs and refusal
path authoritative) and costs a second emission only for the changed subset. If
it ever matters, new refused keys can be synthesized directly from `emit.tsv`
without invoking the runner.

## Why not debug

Debug builds were measured at ~4.5 s vs ~15.2 s per cold build (~3.3x), which
would roughly halve corpus wall-clock. They were rejected as the gate mode
because:

- the committed baseline is a release baseline; a debug run cannot be compared
  against it without a second baseline;
- release is the shipping artifact (`src/main.c:1085`,
  `scripts/crystal_corpus.sh:99`, `scripts/crystal_difference_test.sh:48/73/108`),
  so a release-only regression would be invisible;
- debug/release differ in stack depth and inlining, which can flip CRASH and
  backtrace-rendering results.

The delta runner preserves the release oracle and, on the common change, beats
the debug saving by an order of magnitude. A debug lane can still be added later
as a diagnostic (own baseline, `CRYSTAL_BUILD_MODE` in `env.txt`), but it is not
a substitute for this.

## Open questions

1. **Retention.** Delta archives copy reused logs and `.cr` files, so each
   archive is a full snapshot. Keep the last N (default 5) and prune older ones,
   or hardlink aggressively? Decide when the first archive approaches a few GB.
2. **Cache-key gap.** `env_fp` cannot see a kernel/glibc change that alters
   stack limits or locale collation. `LOOP_CORPUS_FULL_EVERY` is the backstop.
3. **Parallel emission.** `crystal_emission_manifest.sh` is already 16-way; if
   emission ever becomes the floor, add `--jobs` to it rather than duplicating
   the emitter loop in the delta runner.
4. **Skipping emission entirely.** A no-op delta still pays ~81 s because it
   re-emits all 7,939 programs. If `sha256(bin/spinel)` and the test hash match
   the previous run, the previous emit hashes are provably reusable and the
   floor drops to seconds. Deferred: it replaces direct re-emission with a
   binary-identity assumption, which is a different (and weaker) correctness
   argument than the current one.
