# 2026-10-25 — first full-corpus re-baseline (857 PASS)

- Date: 2026-10-25 (iteration 6)
- Run: `.agent-loop/corpus/20261025-031447` (driver, after iteration 5)
- Result: `PASS 857  DIFF 94  EXITDIFF 2  BUILDFAIL 393  REFUSED 6593`
  (`corpus gate rc=0`, `inventory rc=1` — the expected debt).
- Hypothesis: five iterations of single-item fixes should gain exactly the
  seven verified PASSes and show no PASS regression.

## Transitions (baseline -> run)

```
DIFF      test_class_ordering_unrelated_nil      -> PASS   (iteration 3)
DIFF      test_inject_symbol_op                  -> PASS   (iteration 1)
BUILDFAIL test_inject_symbol_root                -> DIFF   (iteration 1, expected)
BUILDFAIL test_inject_symbol_to_proc             -> PASS   (iteration 1)
DIFF      test_integer_times_as_expr             -> PASS   (iteration 2)
BUILDFAIL test_poly_recv_hash_dup                -> DIFF   (unexpected; see below)
DIFF      test_zip_block_unrelated_method        -> PASS   (iteration 4)
DIFF      test_zip_range_stops_at_receiver       -> PASS   (iteration 5)
DIFF      test_zip_range_word_ends               -> PASS   (iteration 5, bonus)
```

No PASS moved: `crystal_corpus_gate.sh` reports `857 PASS baselined, 0
regressions`.

## `test_poly_recv_hash_dup` attribution

The only surprise. To decide whether a loop change caused it, the emitter was
rebuilt in a worktree at the loop base `aa0174961` and this program was emitted
there and at HEAD (`6f77b50d3`): **the emitted Crystal is byte-identical**
(`diff` empty; both `unsupported=0`). So the baseline's `BUILDFAIL` was stale
for this key — the same translation now builds under this Crystal 1.21.1 — and
none of iterations 1–5 touched it.

Its new `DIFF` is a real, pre-existing emitter bug that the build had hidden:
the program prints nothing and dies in `sp_matchdata_get`, because the index arm
`cr_emit_index_call` routes `m[:path_params]` through the MatchData helper when
`cr_expr_may_matchdata` returns true for a poly Hash receiver. Filed as
`test_poly_recv_hash_dup  poly-container  fixable`.

## Adopted bookkeeping

- `test/crystal_corpus_baseline.txt` now carries the run's statuses, preserving
  the original line order so the diff is exactly the nine transitions above.
- `test/crystal_diff_inventory.tsv`: six rows deleted
  (`test_class_ordering_unrelated_nil`, `test_inject_symbol_op`,
  `test_integer_times_as_expr`, `test_zip_block_unrelated_method`,
  `test_zip_range_stops_at_receiver`, `test_zip_range_word_ends`); two added
  (`test_inject_symbol_root`, `test_poly_recv_hash_dup`). Inventory check:
  `PASS (94 DIFF programs classified)` — 27 fixable / 51 structural /
  16 environmental.
- No emission changed in this iteration; the manifest is untouched.

## Conclusion: keep

The baseline is the honest state of the tree, the corpus gate is green, and the
inventory classifies every current DIFF exactly once. M2 stands at 27 fixable
rows. M1 is at 857/1,000.
