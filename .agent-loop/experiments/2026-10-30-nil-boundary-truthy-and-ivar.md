# Two nil-boundary bugs behind the boxed/union front (iteration 288)

## Hypothesis

The `and_nullable_container_poly` BUILDFAIL (`undefined method 'truthy?' for
Hash(...)`) is not a missing feature but a WRONG emission: the condition path
boxed a pinned container read and asked its `truthy?`, while the emitted value
is the naked `Hash(SpValue, SpValue)?`. Chasing it exposed a second one in the
same program: `def initialize(pickup) = @item_pickup = pickup` with
`Game.new(nil)` declared `@item_pickup : Pickup` although the parameter is
emitted `Pickup?` (a call site passes nil), so the assignment cannot compile.

## Fixes

1. `cr_cond_boxed` claims a pinned-container read as boxed, but that carrier is
   the naked Array(SpValue)/Hash(SpValue,SpValue) — not an SpValue. The
   predicate now returns 0 for a read with a pin kind, so `picked && picked[i]`
   keeps Crystal's own nil/truthiness (the ELEMENT read still asks truthy?).
2. A concrete-type ivar assigned straight from a parameter a call site passes nil
   to is declared `T?` (`cr_ivar_gets_nilable_param`). A POLY ivar keeps its
   boxed spelling: `@msg` must stay an SpValue for `sp_or(@msg)`, and widening it
   regressed `test_exception_nonstring_message_typed` (a baselined PASS).

## Result

Measured over the 9 programs whose emission changed:

```
BUILDFAIL -> PASS  test_cond_and_or_unboxed
BUILDFAIL -> PASS  test_safe_nav_or_nil
BUILDFAIL -> DIFF  test_and_nullable_container_poly
```

The new DIFF is the program's next gap (`items[idx]` on a nullable poly array
raises IndexError where Ruby answers nil — the `nil-boundary` family); it is
recorded for the next re-baseline. No PASS lost after the poly-ivar guard.
Expected at HEAD: **PASS 1,167**, DIFF 57, BUILDFAIL 314, REFUSED 6,399.
