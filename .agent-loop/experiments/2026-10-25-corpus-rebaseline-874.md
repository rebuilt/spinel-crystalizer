# 2026-10-25 — sixth full-corpus re-baseline (874 PASS)

- Date: 2026-10-25 (iteration 31)
- Run: `.agent-loop/corpus/20261025-171140` (driver, after iteration 30)
- Result: `PASS 874  DIFF 77  EXITDIFF 2  BUILDFAIL 393  REFUSED 6593`
  (`corpus gate rc=0`, `inventory rc=1` — five stale rows, the expected debt).

## Transitions (baseline 869 -> run 874)

```
DIFF test_inspect                      -> PASS   (iteration 27)
DIFF test_puts_nested_inspect_container -> PASS   (iteration 27 bonus)
DIFF test_matchdata_index_bounds       -> PASS   (iteration 28)
DIFF test_issue_2926                   -> PASS   (iteration 29)
DIFF test_issue_3067                   -> PASS   (iteration 30)
```

No other key changed; `crystal_corpus_gate.sh` reports `874 PASS baselined, 0
regressions` after adoption, and no new DIFFs appeared.

## Adopted bookkeeping

- `test/crystal_corpus_baseline.txt`: run statuses in the original line order
  (diff is exactly the five keys above).
- `test/crystal_diff_inventory.tsv`: those five rows deleted. Inventory:
  `PASS (77 DIFF programs classified)` — **6 fixable / 53 structural /
  18 environmental**.
- No emission changed in this iteration; the manifest is untouched.

## Conclusion: keep

M1: 874/1,000. The six remaining fixable rows are:
`at_exit_returns_proc`, `builtins_integer_digits_reopen`, `format_binary`,
`inject_symbol_root`, `loop_bounded_index_read`,
`send_setter_returns_method_value`.
