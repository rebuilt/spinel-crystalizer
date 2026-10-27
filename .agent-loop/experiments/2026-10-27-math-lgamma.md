# 2026-10-27 — Math.lgamma answers [log|Gamma|, sign]

Item: `test_math_poly_arg_unbox` (BUILDFAIL, `undefined method '[]' for Float64`
at `lg = Math.lgamma(x); lg[0]`).

## Measurement

Ruby's `Math.lgamma(x)` answers a 2-element Array `[log|Gamma(x)|, sign]`;
Crystal's answers the log alone. The runtime already carries
`sp_lgamma_sign` (from the Float::INFINITY work) and it is emitted
unconditionally. `Math.log(8, x)` is fine: Crystal's `Math.log(x, base)` exists.

## Change

`Math.lgamma(arg)` emits `(begin; __sp_lg = sp_math_f(arg);
[Math.lgamma(__sp_lg), sp_lgamma_sign(__sp_lg)]; end)`: the argument is
evaluated once, the value is coerced like every other Math argument (iteration
97's `sp_math_f`), and the pair matches Ruby's shape.

## Result

- `test_math_poly_arg_unbox`: BUILDFAIL → PASS (all twelve lines, including the
  poly `Integer|Float` arguments that flow through `pick`).
- Manifest changed for 3 programs (`issue_3116` stays PASS, `issue_3016` keeps
  its BUILDFAIL on a later seam). Gate green.
