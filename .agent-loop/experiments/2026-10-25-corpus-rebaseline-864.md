# 2026-10-25 — third full-corpus re-baseline (864 PASS)

- Date: 2026-10-25 (iteration 16)
- Run: `.agent-loop/corpus/20261025-090550` (driver, after iteration 15)
- Result: `PASS 864  DIFF 87  EXITDIFF 2  BUILDFAIL 393  REFUSED 6593`
  (`corpus gate rc=0`, `inventory rc=1` — four stale rows, the expected debt).

## Transitions (baseline 860 -> run 864)

```
DIFF test_array_mul_negative_raises      -> PASS   (iteration 12)
DIFF test_array_negative_index_too_small -> PASS   (iteration 13)
DIFF test_str_clamp_range_var            -> PASS   (iteration 14)
DIFF test_string_range_step_block        -> PASS   (iteration 15)
```

No other key changed; `crystal_corpus_gate.sh` reports `864 PASS baselined, 0
regressions` after adoption, and no new DIFFs appeared.

## Adopted bookkeeping

- `test/crystal_corpus_baseline.txt`: run statuses in the original line order
  (diff is exactly the four keys above).
- `test/crystal_diff_inventory.tsv`: those four rows deleted. Inventory:
  `PASS (87 DIFF programs classified)` — **18 fixable / 52 structural /
  17 environmental**.
- No emission changed in this iteration; the manifest is untouched.

## Conclusion: keep

M1: 864/1,000. M2: 18 fixable rows. The string-range family's last row
(`test_string_upto_and_range`) is next.
