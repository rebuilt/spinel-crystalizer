# 2026-10-26 — ninth full-corpus re-baseline (887 PASS)

- Date: 2026-10-26 (driver iteration 6 / loop 47)
- Run: `.agent-loop/corpus/20261026-112922` (driver, after restarted iteration 5)
- Result: `PASS 887  DIFF 74  EXITDIFF 2  BUILDFAIL 382  REFUSED 6594`
  (`corpus gate rc=0`; `inventory rc=0` — no stale and no unclassified rows).

## Transitions (baseline 879 -> run 887)

```
BUILDFAIL test_array_to_h_boxed_element_errors -> PASS   (iteration 42)
REFUSED   test_array_to_h_nonarray_elements    -> PASS   (iteration 42)
BUILDFAIL test_array_to_h_pair_check           -> PASS   (iteration 42)
BUILDFAIL test_array_to_h_user_class_slot      -> PASS   (iteration 42)
BUILDFAIL test_argf_reads_whole_lines          -> PASS   (iteration 44)
BUILDFAIL test_struct_member_dynamic_key       -> PASS   (iteration 45)
BUILDFAIL test_struct_dig_missing_key          -> PASS   (iteration 45)
BUILDFAIL test_struct_dig                      -> PASS   (iteration 46)
```

No other key changed. (`test_hash_to_h_block_one_param` was already PASS in the
879 baseline; the earlier subset note that counted it as a gain was wrong.)

## Adopted bookkeeping

- `test/crystal_corpus_baseline.txt`: run statuses in the original line order
  (diff is exactly the eight keys above).
- `test/crystal_diff_inventory.tsv`: unchanged — the run reports **0 fixable**
  rows, and every DIFF is already classified (74: 56 structural / 18
  environmental). M2 is complete.
- No emission changed in this iteration; the manifest is untouched.

## Conclusion: keep

M1: 887/1,000. M3: 382 BUILDFAILs. Next: the poly-hash `Hash(…)#[]=` cluster.
