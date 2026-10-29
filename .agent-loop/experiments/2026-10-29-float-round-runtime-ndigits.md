# Float rounding with a runtime ndigits picks the class by value (DIFF→PASS)

Date: 2026-10-29 (iteration 262)
Frontier item: the DIFF scan. `test_float_round_truncate_ndigits` was a
`crash:overflow` DIFF: a non-literal `n` left `Float#round/truncate/floor/ceil`
returning Crystal's `Float64`, so `round(0)`/`truncate(0)` printed `3.0` where
CRuby prints `3`, and the scaling form hit `10.0 ** 400 == Inf` and answered
`NaN` (then `Arithmetic overflow` for `truncate(2.5, 1000)`).

## Probe

```
ruby:    2.5.round(0)          => 3        (Integer; ties away)
         2.5.round(0).class    => Integer
         1.23.round(-400)      => 0        (Integer)
         1.23.round(400)       => 1.23     (Float, value unchanged)
         9.9.floor(-500)       => 0
crystal: 2.5.round(0)          => 2.0      (Float, ties EVEN)
         1.23.round(-400)      => NaN      (10.0 ** 400 is Inf)
```

The emitter already picks Integer for a *literal* ndigits <= 0 (appending
`.to_i`) and leaves a non-literal argument as `Float64` — a documented
compromise (`test_float_round_nonliteral` normalizes through `.to_i`). A runtime
ndigits still has to choose by value, so the answer is a union.

A `/tmp` probe confirmed the shape compiles and dispatches:

```crystal
def sp_flt_nd_round(x : Float64, n : Int64) : Float64 | Int64
  return x if n > 308
  return 0_i64 if n < -308
  return x.round(n, mode: :ties_away).to_i64 if n <= 0
  x.round(n, mode: :ties_away)
end
p sp_flt_nd_round(2.5, 0)        # 3
p sp_flt_nd_round(2.5, 0).class  # Int64 (routed through sp_class_of -> "Integer")
p sp_flt_nd_round(1.5, 2) * 2    # 3.0 (union arithmetic dispatches)
```

## Fix

A non-literal ndigits now routes through conditional `sp_flt_nd_round/ceil/
floor/truncate` helpers (`g->uses_flt_nd`), which return `Float64 | Int64`:
Integer when `n <= 0`, Float when `n > 0`. The scale is clamped — `n > 308`
returns the value unchanged, `n < -308` returns `0` — because `10.0 ** n` is
`Inf` there and CRuby's answer is the unchanged value / zero. `ceil` at a
negative scale past `Int64` is a Bignum in CRuby, which the backend cannot
represent, so that branch raises `OverflowError` rather than a wrong `0`. The
literal path is untouched.

## Measurement

Manifest delta is exactly three programs: `test_float_round_truncate_ndigits`
**DIFF → PASS**; `test_float_round_nonliteral` and
`test_user_eq_dispatch_fills_default` re-emit the helper (their non-literal
`round` call sites) and still PASS. A targeted corpus run over all 79 programs
mentioning `.round(`/`.truncate(`/`.floor(`/`.ceil(` with an argument reports the
same single status change and no regressions.

Expected at HEAD: **PASS 1,124**, DIFF 64, BUILDFAIL 323, REFUSED 6,426. The
`test_float_round_truncate_ndigits` inventory row goes stale and is removed at
the next adoption.
