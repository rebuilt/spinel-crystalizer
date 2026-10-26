# 2026-10-26 — triaging the 24 build timeouts in corpus run 20261026-141351

- Date: 2026-10-26 (driver iteration 11 / loop 52)
- Trigger: the driver reported "The last full-corpus run REGRESSED a baselined
  PASS" for `.agent-loop/corpus/20261026-141351`.
- Baseline at the time: PASS 887, DIFF 74, BUILDFAIL 382, REFUSED 6594,
  EXITDIFF 2. The run: PASS 866, DIFF 73, BUILDTIMEOUT 24, BUILDFAIL 378,
  REFUSED 6596, EXITDIFF 2.

## Reading the run

`corpus-gate.txt` lists exactly 22 `PASS -> BUILDTIMEOUT` regressions and the
transition diff adds 2 more, `DIFF -> BUILDTIMEOUT` (`test_float_to_s_fixed_1e15`,
`test_format_binary`). Every regression is a **build timeout**, not a run-time
disagreement. `inventory-check.txt` then reports the two timed-out DIFF rows as
stale and `test_gc_roots_beyond_array` (iteration 51) as unclassified.

The other transitions are the last three iterations' intended ones:

```
BUILDFAIL -> REFUSED  test_hash_mixed_key_writes        (iteration 49)
BUILDFAIL -> REFUSED  test_hash_poly_value_local        (iteration 49)
BUILDFAIL -> PASS     test_class_named_like_native_class (iteration 50)
BUILDFAIL -> DIFF     test_gc_roots_beyond_array        (iteration 51)
```

## Hypothesis

The 24 timeouts are host load, not an emitter change: none of the 24 programs'
emitted code changed in iterations 49–51 (the emission manifests for those
iterations moved exactly the 4 programs above), the timeout logs are **0 bytes**
(killed at the 300 s cap with no diagnostic), and the machine's load average at
the time was 28 (15 min) / 19.8 (5 min) against 24 cores — the driver runs 16
cold-cache `crystal build --release` jobs, each with its own `CRYSTAL_CACHE_DIR`.

## Discriminating run

Re-ran only those 24 programs with the current emitter, 4 jobs, and a 1200 s
build cap (so a real compile cannot hide behind the timeout):

```sh
awk '$1=="BUILDTIMEOUT"{print "test/"$2".rb"}' \
  .agent-loop/corpus/20261026-141351/results.txt > /tmp/to24list.txt
CRYSTAL_CORPUS_BUILD_TIMEOUT=1200 \
  bash scripts/crystal_corpus.sh /tmp/to24list.txt /tmp/to24run 4
```

Result: **22 PASS, 2 DIFF** — i.e. every baselined PASS recovered, and the two
DIFFs are exactly `test_float_to_s_fixed_1e15` and `test_format_binary`, which
are DIFF in the baseline. No timeout with the longer cap.

## Conclusion

The run is invalid as a baseline (build-timeout artifact under load), and
`test/crystal_corpus_baseline.txt` was never modified (`git diff` on it is
empty). The true corpus state after iterations 49–51 is:

```
PASS 888   DIFF 75   BUILDFAIL 378   REFUSED 6596   EXITDIFF 2
```

(887 + `class_named`; 74 + `gc_roots`; 382 − 2 REFUSED − 1 PASS − 1 DIFF.)

No re-baseline: the run does not gain PASSes (866 < 887), and a baseline can only
be adopted from a full run. The pending `test_gc_roots_beyond_array` inventory row
also waits for that adoption (until then the row is stale against the baseline).

Operational note (no script changed while the driver is running): the corpus
runner's 300 s build cap is smaller than a cold-cache release build can take when
the host is loaded. `CRYSTAL_CORPUS_BUILD_TIMEOUT` / `LOOP_CORPUS_JOBS` in the
driver's environment are the knobs; a longer cap avoids false BUILDTIMEOUTs
without weakening any correctness check.
