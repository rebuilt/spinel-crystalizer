# `obj.method(:m).call(args)` rewritten at the call site (implemented, measured, REVERTED)

Date: 2026-11-05 (iteration 682) — no source change.

## Why this shape

Frontier item (2) is the first-class `method(:m)` value (134 corpus programs
mention `.method(:`; 130 are REFUSED). The corpus uses it in two shapes: **385
`.call` sites** and **51 `&` sites** (`grep` over `test/*.rb`). Since Crystal has
no Method value, the smallest faithful piece is a CALL-SITE rewrite: a bound
method that is immediately `.call`ed is just the direct dispatch it performs.

## Implemented

`cr_emit_call_special`: `X.method(:lit).call(args)` (the receiver's `method`
call with one literal Symbol, no block) emits `X.m(args)` — `self.m(args)` for an
implicit receiver — carrying the call's own block through. Probe:

```ruby
class A; def f(x) = x * 2; end
p A.new.method(:f).call(4)     # emits p(A.new().f(4_i64)), prints 8 like CRuby
```

## Measured

Manifest delta 5 programs, all emitted and run:

```
test_combination_blockless_boxed_enumerator: REFUSED -> BUILDFAIL
test_method_obj_bare_resolves_like_call:      REFUSED -> BUILDFAIL
test_strbuf_accumulator_lent:                 REFUSED -> BUILDFAIL
test_method_object_poly_builtin_receiver:     CHANGED (stays BUILDFAIL)
test_setter_nullable_result:                  REFUSED -> DIFF
```

**Zero gains**: every affected program uses its bound-method value in OTHER ways
too (stored in a local, passed as an argument, `&`-converted, `arity`/`name`
read), so the call-site rewrite only unblocks them into their next seam — four
exposures and one DIFF, no PASS. Reverted; the tree is at HEAD.

## Conclusion

`method(:m)` needs the VALUE model (a bound-method object carrying receiver +
name + arity, with `call`/`to_proc`/`arity` on it), not a call-site rewrite: the
rewrite alone converts honest refusals into exposures. The measured shape counts
(385 `.call`, 51 `&`) are recorded here for that rung.

## State

Tree at HEAD (`b8cfc2e8a`), gate green (manifest PASS, inventory PASS at 32
rows). Counts unchanged: **PASS 1,586 / DIFF 32 / BUILDFAIL 272 / REFUSED
7,267**.
