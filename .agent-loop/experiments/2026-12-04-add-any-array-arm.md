# n264 — the `Array` arm on `sp_add_any`

## Hypothesis

`test_reduce_no_init_hash_merge` (n263's REFUSED->DIFF exposure) folds
`[[1], [2], [3]].reduce { |x, y| x + y }`. The analyzer types the block
parameters POLY, so the emitter spells the `+` as `sp_add_any(x, y)`, whose arm
set has Int/Float/String/SpStr/SpValue but no Array — the catch-all raised
`TypeError: no implicit conversion of Array into Array` where CRuby answers
`[1, 2, 3]`. Crystal's own `Array#+` is Ruby's concatenation, so one restricted
overload closes it.

## Probe (Crystal 1.19.1)

```crystal
def sp_add_any(x : Array(T), y : Array(U)) : Array(T | U) forall T, U
  x + y
end
p sp_add_any([1, 2], [3])        # [1, 2, 3]
p sp_add_any([1, 2], [1.5])      # [1, 2, 1.5]
p [[1], [2], [3]].reduce { |x, y| sp_add_any(x, y) }  # [1, 2, 3]
```

Return type `Array(T | U)` matches Crystal's `Array#+`; same element types
collapse to the concrete `Array(T)`, so a fold over `Array(Array(Int64))`
satisfies `Enumerable#reduce`'s `T, T -> T` block contract.

## Change

One overload added to the `uses_add_any` helper block, before the unrestricted
catch-all; the Int/Float/String/SpStr/SpValue arms are untouched (an Array +
non-Array still reaches `sp_binop_bad`, Ruby's TypeError).

## Measured

- The emission manifest delta is exactly the 92 programs that contain
  `sp_add_any` (the helper block is emitted whenever `uses_add_any` is set, so
  every caller's hash changes even where the call shapes do not).
- All 92 re-run through `scripts/crystal_corpus.sh` (8 jobs): 80 PASS, 11
  BUILDFAIL, 1 DIFF. Exactly one status transition against the adopted
  baseline: `test_reduce_no_init_hash_merge` **DIFF->PASS**, 0 PASS regressions.
- The single remaining DIFF, `test_each_params_literal_empty_row`, is DIFF in
  the baseline too (unchanged).
