# 2026-10-28 — case-mapping methods with option arguments on a union receiver

- Date: 2026-10-28 (driver iteration 35 / loop 76)
- Items: `test_poly_case_option_evaluation`, `test_poly_case_surplus_options`
  (`undefined method 'upcase' for Int64 (Int64 | String | Symbol)`).
- Ruby behavior (probed): `upcase`/`downcase`/`capitalize`/`swapcase` with
  option arguments raise **ArgumentError** for a String AND a Symbol receiver
  (options invalid/too many), **NoMethodError** for an Integer — and the option
  arguments are evaluated (they print) BEFORE the raise.

## Change

A case-mapping call with 1..8 arguments on a poly/union receiver goes through
`sp_case_op(x, name, *opts)`: the String and Symbol arms raise
`ArgumentError("invalid option")`, the fallback raises
`NoMethodError("undefined method '...' for an instance of X")`. Passing the
options as helper arguments evaluates them in order, which is the observable
part of the test. `class NoMethodError` is emitted with the helper when needed.

## Result

```
test_poly_case_option_evaluation  BUILDFAIL -> PASS
test_poly_case_surplus_options    BUILDFAIL -> PASS
```

Manifest changed for exactly those two programs. `test_poly_recv_class_value_split_limit`
stays BUILDFAIL: its shape is `...map(&:upcase)` (a symbolic-proc zero-argument
`upcase` on a poly hash value), a different seam. Expected corpus: **PASS 915,
DIFF 72, BUILDFAIL 347, REFUSED 6,603**.
