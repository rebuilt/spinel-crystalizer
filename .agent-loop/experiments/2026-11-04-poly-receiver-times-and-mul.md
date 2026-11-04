# `times` and `*` on a poly/union receiver

Iteration 635 (2026-11-04), M3 item: the BUILDFAIL row
`poly_times_block_param_typed` (a poly receiver's `times` and `*`).

## Hypothesis

`n = [3, "s", nil][i]` has the emitted type `Int64 | String | Nil`.
`n.times { |i| … }` has no Crystal spelling (only `Int#times` exists), and
`j * 10` on the same union has no `*` either. Both need Ruby's per-kind
answers: an Integer drives `times`, a numeric/String/Array `*`, and anything
else raises NoMethodError.

## Commands and probes

```
bin/spinel --target crystal test/poly_times_block_param_typed.rb -S > p.cr
crystal build --release -o p.bin p.cr; ./p.bin > got.out
ruby test/poly_times_block_param_typed.rb > ref.out; diff -u ref.out got.out
```

Before: `undefined method 'times' for String (Int64 | String | Nil)`, then
`undefined method '*' for Nil`. A standalone Crystal probe of the
helper-with-block shape (`sp_times_any(n) do |i| … end`) works on a union
receiver.

## Change

- `times` with a block on a poly/union receiver routes through
  `sp_times_any`: `n.times { |i| yield i.to_i64 }` for an Int (Ruby's index is
  an Integer), else Ruby's NoMethodError.
- `*` on a poly/union receiver routes through `sp_mul_any`: Int/Float products,
  String and SpStr repeat, Array repeat (`x * n`), and NoMethodError otherwise.
  The Array arm was added after the targeted run caught
  `test_yield_receiver_builtin_star_plusat_prepend_slice_bang` regressing
  (`yield * 2` on an Array); with it that PASS is restored.

## Result

The target is byte-identical to CRuby. Manifest delta is 43 programs (the
`sp_mul_any` arm is broad); the targeted 43-program run keeps its 27 PASSes
and 15 other BUILDFAILs and moves the target **BUILDFAIL→PASS**, **0
regressions**. Gate green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2).
Expected at HEAD **PASS 1,548 / DIFF 37 / BUILDFAIL 296**.
