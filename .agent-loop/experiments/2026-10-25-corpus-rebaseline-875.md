# 2026-10-25 — seventh full-corpus re-baseline (875 PASS)

- Date: 2026-10-25 (iteration 36)
- Run: `.agent-loop/corpus/20261025-194611` (driver, after iteration 35)
- Result: `PASS 875  DIFF 76  EXITDIFF 2  BUILDFAIL 393  REFUSED 6593`
  (`corpus gate rc=0`, `inventory rc=1` — one stale row).

## Transitions (baseline 874 -> run 875)

```
DIFF test_builtins_integer_digits_reopen -> PASS   (iteration 35)
```

No other key changed; `crystal_corpus_gate.sh` reports `875 PASS baselined, 0
regressions` after adoption. No new DIFFs.

## Adopted bookkeeping

- `test/crystal_corpus_baseline.txt`: run statuses in the original line order
  (diff is exactly the key above).
- `test/crystal_diff_inventory.tsv`: that row deleted. Inventory:
  `PASS (76 DIFF programs classified)` — **2 fixable / 56 structural /
  18 environmental**.
- No emission changed in this iteration; the manifest is untouched.

## Conclusion: keep

M1: 875/1,000. The two remaining fixable rows are `test_at_exit_returns_proc`
and `test_send_setter_returns_method_value`; both were inventoried early as
value-model seams.
