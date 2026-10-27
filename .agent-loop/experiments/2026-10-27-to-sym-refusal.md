# 2026-10-27 — String#to_sym on a run-time String is refused by name

Item: the `undefined method 'to_sym' for String` family (2 programs).

## Measurement

`crystal eval 'p "abc".to_sym'` → `undefined method 'to_sym' for String`: Crystal
has no `String#to_sym` at all (symbols are compile-time only), so no emitted
`.to_sym` can build. `test_safe_nav_no_c_nil_result` calls it through safe
navigation (`v&.to_sym`), whose receiver is poly (`String | Nil`), and
`test_boxed_symbol_string_predicates` through a poly receiver as well.

## Change

`cr_missing_method` refuses `to_sym`/`intern` on any receiver that is not
statically a Symbol (a Symbol receiver is identity and keeps working), with the
reason "Crystal cannot create a Symbol from a run-time String (symbols are
compile-time)". The first attempt gated on `TY_STRING` only and never fired for
the safe-nav/poly receiver — the lesson is that a missing *method* must be
refused by name regardless of the receiver's static kind.

## Result

- `test_safe_nav_no_c_nil_result`: BUILDFAIL → REFUSED (at line 8).
- `test_boxed_symbol_string_predicates`: BUILDFAIL → REFUSED.
- Manifest: 2 programs move from emitted to refused; both re-run REFUSED. No
  PASS regression. Gate green.
