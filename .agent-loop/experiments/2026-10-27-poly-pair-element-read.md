# 2026-10-27 — the lgamma element read is a poly-index seam (no change landed)

Item: `test_issue_3016` (BUILDFAIL, `undefined method 'finite?' for Int32
(compile-time type is (Float64 | Int32))` at `r[0].finite?`).

## Two measured attempts, both reverted

1. **Emit the lgamma pair as a Crystal Tuple** (`{Math.lgamma(x), sign}` instead
   of an Array). The tuple is Ruby-shaped under `p` (the renderer prints tuples as
   arrays), and `test_math_poly_arg_unbox` still PASSed — but `r[0]` is emitted as
   `r[0_i64]`, and Crystal's `Tuple#[](index : Int)` answers the UNION of the
   element types (`Float64 | Int32`), so `.finite?` still does not compile.
2. **Emit a literal index for a poly receiver** (`r[0]`, a compile-time constant
   so `Tuple#[]` answers the element type). The emitted index stayed
   `r[0_i64]`: the analyzer types `r` (a local bound to a pair) as an array kind,
   not poly/unknown, so the new arm never fired.

## Conclusion

`r[0]` on a multi-value result is a POLY ELEMENT READ: Ruby dispatches
`.finite?` on whatever `r[0]` holds, and the backend would need either (a) the
analyzer's element types preserved through the local, or (b) dynamic dispatch on
the read (`sp_send`), which is the parked poly-dispatch rung. Both are
representation work, not a spelling fix. No source change landed this turn; the
tree is at `a1fe96e6b` and the gate is green.
