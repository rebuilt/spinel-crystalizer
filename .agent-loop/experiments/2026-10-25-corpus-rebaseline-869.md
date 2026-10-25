# 2026-10-25 — fifth full-corpus re-baseline (869 PASS)

- Date: 2026-10-25 (iteration 26)
- Run: `.agent-loop/corpus/20261025-142447` (driver, after iteration 25)
- Result: `PASS 869  DIFF 82  EXITDIFF 2  BUILDFAIL 393  REFUSED 6593`
  (`corpus gate rc=0`, `inventory rc=1` — two stale rows, the expected debt).

## Transitions (baseline 867 -> run 869)

```
DIFF test_float_step_to_a     -> PASS   (iteration 22)
DIFF test_file_reopen_closed  -> PASS   (iteration 23)
```

No other key changed; `crystal_corpus_gate.sh` reports `869 PASS baselined, 0
regressions` after adoption, and no new DIFFs appeared.

## Adopted bookkeeping

- `test/crystal_corpus_baseline.txt`: run statuses in the original line order
  (diff is exactly the two keys above).
- `test/crystal_diff_inventory.tsv`: those two rows deleted. Inventory:
  `PASS (82 DIFF programs classified)` — **10 fixable / 54 structural /
  18 environmental**.
- No emission changed in this iteration; the manifest is untouched.

## Conclusion: keep

M1: 869/1,000. The ten remaining fixable rows are the hard tail:
`at_exit_returns_proc`, `builtins_integer_digits_reopen`, `format_binary`,
`inject_symbol_root`, `inspect`, `issue_2926`, `issue_3067`,
`loop_bounded_index_read`, `matchdata_index_bounds`,
`send_setter_returns_method_value`.
