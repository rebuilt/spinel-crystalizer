# 2026-10-27 — Math.<fn> argument coercion

Item: `test_math_fn_nil_typeerror` (BUILDFAIL, `undefined method 'to_f' for
Array(Int64)` with a `Array | String | Symbol | Nil` argument).

## Measurement

Ruby's `Math.<fn>` accepts only a real Numeric and raises
`TypeError: can't convert <what> into Float` for anything else, where `<what>`
is `nil` for nil and the class name otherwise (String, Symbol, Array). Crystal's
Math casts with `to_f64`, which does not compile for a union, and its message
would differ.

## Change

A `Math.<name>(...)` call whose first argument is not statically numeric emits
`Math.<name>(sp_math_f(arg), ...)`; `sp_math_f` accepts Int/Float and raises
Ruby's TypeError otherwise, naming `nil`/the class through `sp_math_name`.
Emitted behind `uses_math_f` (the TypeError class comes from the shared
condition).

## Result

- `test_math_fn_nil_typeerror`: BUILDFAIL → PASS (all four TypeErrors and the
  numeric answers byte-identical).
- Manifest changed for 2 programs; `test_math_poly_arg_unbox` stays BUILDFAIL
  (its next error is elsewhere). Gate green.
