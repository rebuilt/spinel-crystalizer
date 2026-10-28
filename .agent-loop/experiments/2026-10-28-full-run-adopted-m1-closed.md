# 2026-10-28 — adopting the full run: M1 closes at 1,012 PASS

## Item

STATE's first frontier item: adopt the driver's loop-owned full corpus run and
re-baseline only from it. Run `20261028-083539` appeared (COMPLETE, 7,939
programs), and it is the first full run since the 969 adoption.

## Verification before touching the baseline

```sh
# status counts from the runner's own table
awk -F'\t' '{c[$4]++} END{for(k in c) printf "%s %d\n", k, c[k]}' \
    .agent-loop/corpus/20261028-083539/meta.tsv
# PASS 1012  BUILDFAIL 320  DIFF 71  EXITDIFF 2  REFUSED 6534  (7,939 total)

# the run is clean against the OLD baseline (no PASS lost)
bash scripts/crystal_corpus_gate.sh /tmp/opencode/newbase.txt \
    test/crystal_corpus_baseline.txt
# crystal-corpus-gate: PASS (969 PASS baselined, 0 regressions)

bash scripts/crystal_diff_inventory.sh /tmp/opencode/newbase.txt
# crystal-diff-inventory: PASS (71 DIFF programs classified)
```

Set difference against the old baseline: **43 programs gained, 0 lost**
(`comm` on the PASS key sets). Gained, first few: `array_combination`,
`array_combination_block`, `array_pack_returns_string`, `begin_else_value`,
`binary_string_length_bytes`, `block_tail_rescue_modifier`, `boxed_range_step`,
`boxed_string_key_handle`, … (the pack/`to_i`/boxed-array/store rungs of
iterations 159–166, plus `catch`/`throw` and `equal?`).

## Adoption

`test/crystal_corpus_baseline.txt` now holds the run's statuses (62 lines
changed: 43 PASS plus 19 BUILDFAIL→other transitions; the four former
BUILDTIMEOUT programs are PASS). Re-validated after the copy:

```sh
bash scripts/crystal_corpus_gate.sh /tmp/opencode/newbase.txt   # PASS (1012, 0 regressions)
bash scripts/crystal_diff_inventory.sh /tmp/opencode/newbase.txt # PASS (71)
```

**M1 is closed**: 1,012 ≥ 1,000 PASS with zero regressions and a deliberate
re-baseline, exactly the milestone's criterion. `GOAL.md` ticks the box and
records the count; M3 (zero BUILDFAIL rows) is the active milestone.

## One commit of lag, recorded

The run started at 08:35:39, i.e. at `665198b27` (the `equal?` rung). Iteration
173's cluster commit (`4d0b23698`) lands after it, and its effect on the corpus
is known from the subset measurement: `test_hash_update_multi_arg` becomes PASS
and `test_array_new_copy` / `test_array_fill_string_alias` /
`test_array_fill_widen` become named refusals (the last was a baseline
BUILDFAIL). The next loop-owned run should therefore read **1,013 / 71 / 2 /
317 / 0 / 6,536**; the adopted baseline is conservative for those four programs
(it records the pre-cluster statuses, so the gate cannot see them as
regressions).
