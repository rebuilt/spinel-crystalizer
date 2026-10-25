# 2026-10-25 — second full-corpus re-baseline (860 PASS)

- Date: 2026-10-25 (iteration 11)
- Run: `.agent-loop/corpus/20261025-062345` (driver, after iteration 10)
- Result: `PASS 860  DIFF 91  EXITDIFF 2  BUILDFAIL 393  REFUSED 6593`
  (`corpus gate rc=0`, `inventory rc=1` — three stale rows, the expected debt).

## Transitions (baseline 857 -> run 860)

```
DIFF test_masgn_const_array_unless_index -> PASS   (iteration 7)
DIFF test_hash_all_pattern               -> PASS   (iteration 9)
DIFF test_string_clamp_ranges            -> PASS   (iteration 10)
```

No other key changed: 857 + 3 = 860, and `crystal_corpus_gate.sh` reports
`860 PASS baselined, 0 regressions` after adoption. No new DIFFs appeared, so no
new inventory rows are needed.

## Adopted bookkeeping

- `test/crystal_corpus_baseline.txt`: statuses from the run, original line order
  preserved (diff is exactly the three keys above).
- `test/crystal_diff_inventory.tsv`: those three rows deleted. Inventory:
  `PASS (91 DIFF programs classified)` — **22 fixable / 52 structural /
  17 environmental**.
- No emission changed in this iteration; the manifest is untouched.
- `test_string_multiply_overflow` keeps its row and its `environmental`
  disposition (still a DIFF against live CRuby 4.0.6).

## Conclusion: keep

M1: 860/1,000. M2: 22 fixable rows. Next family item is
`test_array_mul_negative_raises` (Array#* negative message), followed by the
`[]=` too-small index text.
