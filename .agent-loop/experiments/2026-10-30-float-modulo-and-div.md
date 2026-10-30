# Float modulo's signed zero, `modulo`, `div` and integer `/=` (iteration 282)

## Hypothesis

The refusal frontier's next coherent numeric rung: `Numeric#modulo` was refused
by name (2 sole-obstacle programs) and `test_float_modulo` also carries mixed
Integer/Float `%`, which has no Crystal overload. Crystal's `Float#%` is floored
but loses CRuby's signed zero (`-2.0 % 2.0` is `0.0` in Crystal, `-0.0` in Ruby).

## Probe (CRuby 4.0.6 vs Crystal 1.21)

```
Ruby:   -2.0 % 2.0 -> -0.0;  2.0 % -2.0 -> 0.0;  -4 % 2.0 -> -0.0
        -5.5 % 2 -> 0.5;  5.5 % -2 -> -0.5     (division-sign rule, matches)
        -5.5 % INF -> INF;  5.5 % -INF -> -INF;  -5.5 % -INF -> -5.5
        0.0 % -INF -> 0.0;  -0.0 % INF -> -0.0;  INF % 2 -> NaN
        5.0 % 0.0 -> ZeroDivisionError
        -13.div(4) -> -4;  5.5.div(2) -> 2;  -13.modulo(4) -> 3
        x = -13; x /= 4 -> -4 (Integer)
Crystal: -2.0 % 2.0 -> 0.0 (wrong zero sign); 5.5 % -5.5/2 mixed pairs do not
        compile; 5.0 % 0.0 raises DivisionByZeroError; Int#% and Int#modulo are
        already floored; Int has no `div`; `x /= 4` yields a Float.
```

## Result

Three pieces of one numeric rung:

1. `sp_flt_mod(x, y)` reproduces CRuby's flodivmod: an infinite divisor with a
   finite dividend answers the dividend (or the divisor when the signs differ),
   and a zero result keeps the DIVIDEND's sign (the sign probe `1.0 / x < 0`
   recovers it). Verified against the 20-case probe table above.
2. A `%` whose operands are Float/mixed Integer-Float emits `sp_flt_mod(
   (recv).to_f64, (arg).to_f64)`; an all-Integer pair keeps Crystal's `%`
   (already floored).
3. `Numeric#modulo` is the same algorithm (`%` for Int/Int, the helper
   otherwise), `Integer#div` is `//` (floor), and an integer local's `/=` emits
   `//=` so Ruby's floor division keeps the Integer type.

Measured over all 276 programs mentioning `%`, `.modulo(` or `.div(`:

```
REFUSED -> PASS  test_float_modulo
REFUSED -> PASS  test_int_div_mod_pow2_const
CHANGED (DIFF stays DIFF) test_error_protocol_edges (its `5.0 % 0` now raises,
        as Ruby does; the remaining diff is Crystal's DivisionByZeroError class
        name against Ruby's ZeroDivisionError)
```

No PASS lost, no new DIFF. Manifest delta is exactly those three programs.
Expected at HEAD: **PASS 1,160**, DIFF 57, BUILDFAIL 318, REFUSED 6,402.
