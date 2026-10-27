# 2026-10-27 — `to_s(base)` on a boxed value

Follow-up to the boxed-ivar landing (its 12 REFUSED→BUILDFAIL cases). One of them
is a plain, non-interprocedural shape:

```
class A
  def initialize(x) = @a = x
  def hex = "0x#{@a.to_s(16)}"   # @a is poly: Integer / a user class / Float
end
```

Crystal's `SpValue#to_s` takes an IO, so `@a.to_s(16)` emitted
`SpValue#to_s(Int64)` and did not compile.

## Change

`x.to_s(base)` on a poly/boxed receiver emits `sp_to_s_base(x, base)`: an Integer
renders in that base (`255.to_s(16)` → `"ff"`), every other receiver raises
ArgumentError ("wrong number of arguments (given 1, expected 0)"), which is what
CRuby does for a user object or a Float.

## Result

- `test_poly_to_s_base_user_to_s`: PASS (was REFUSED in the adopted baseline).
- Manifest changed for exactly that program.

## The other 11 follow-ups

Measured (iteration 127): all of them are INTERPROCEDURAL — the boxed value
escapes through a getter (`def content_type; @ct; end`) and the concrete method
(`name`, `<<`, `*`, an `SpValue` index) is called on the getter's result. The
local read-safety scans (`cr_ivar_receiver_call`, an operand table) either do not
see those call sites or over-refuse the two passing canaries, so they need the
poly-dispatch rung (dispatch on the boxed value's runtime class) rather than a
predicate.
