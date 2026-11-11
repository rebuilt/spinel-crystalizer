# NilClass#rationalize / #to_r answer Rational(0, 1)

Iteration 892 (2026-11-10). Item: `test_nil_rationalize_variable` (BUILDFAIL).

## Measurement

```
bin/spinel --target crystal test/nil_rationalize_variable.rb -S
```

emitted

```
r = nil
p(r.not_nil!.rationalize())
p(r.not_nil!.to_r())
p(nil.rationalize())
```

`crystal build` failed at the third line, `undefined method 'rationalize' for
Nil`; the first two lines compiled (Nil#not_nil! answers NoReturn) but would
have raised `NilAssertionError` at run time. CRuby prints `(0/1)` three times.

The local `r` is not `comp_ntype == TY_NIL` (the analyzer widens a nil-only
local), so the arm also consults `cr_expr_definite_nil`, the predicate the
NoMethodError arm already uses for the same shape.

## Change

`cr_emit_call`'s NilClass conversion arm (beside `to_i`/`to_f`) now claims a
zero-argument `rationalize`/`to_r` on a definite-nil receiver and emits
`sp_rat_make(0, 1)` (the gated `SpRational` from iteration 888: inspect
`(0/1)`, to_s `0/1`).

## Result

- `test_nil_rationalize_variable` BUILDFAIL -> PASS byte-identical to CRuby.
- A 100-program `*rational*`/`*to_r*`/`*nilclass*`/`*rationalize*` subset: the
  only transition is that gain; `test_nilclass_bool_ops_conversions` stays
  BUILDFAIL (it now reaches `nil & true`), 94 REFUSED programs held.
- Manifest delta exactly `test_nil_rationalize_variable` and
  `test_nilclass_bool_ops_conversions` (the second only moves to its next seam).
- Gate green.

## Residual (measured, not landed)

A maybe-nil receiver produced by a user METHOD tail (`def f; nil; end;
p f.rationalize`) is emitted `f.rationalize` behind `cr_call_may_nil`'s
`.not_nil!` and raises instead of answering `(0/1)`; covering it needs a
runtime nil test plus each non-nil kind's own `rationalize` (Float/Rational/
Complex), which is the larger Rational value model. No corpus program puts a
nil `rationalize`/`to_r` receiver in that position, so it stays out of this
rung.
