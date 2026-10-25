# 2026-10-25 — fourth full-corpus re-baseline (867 PASS)

- Date: 2026-10-25 (iteration 21)
- Run: `.agent-loop/corpus/20261025-113742` (driver, after iteration 20)
- Result: `PASS 867  DIFF 84  EXITDIFF 2  BUILDFAIL 393  REFUSED 6593`
  (`corpus gate rc=0`, `inventory rc=1` — three stale rows, the expected debt).

## Transitions (baseline 864 -> run 867)

```
DIFF test_string_upto_and_range       -> PASS   (iteration 17)
DIFF test_string_to_i_signed_minimum  -> PASS   (iteration 18)
DIFF test_format_interp_binary        -> PASS   (iteration 20)
```

No other key changed; `crystal_corpus_gate.sh` reports `867 PASS baselined, 0
regressions` after adoption, and no new DIFFs appeared.

## Adopted bookkeeping

- `test/crystal_corpus_baseline.txt`: run statuses in the original line order
  (diff is exactly the three keys above).
- `test/crystal_diff_inventory.tsv`: those three rows deleted. Inventory:
  `PASS (84 DIFF programs classified)` — **14 fixable / 53 structural /
  17 environmental**.
- No emission changed in this iteration; the manifest is untouched.

## Conclusion: keep

M1: 867/1,000. M2: 14 fixable rows. Next: `test_float_step_to_a`, then the
remaining singletons and the harder core-semantics rows.
