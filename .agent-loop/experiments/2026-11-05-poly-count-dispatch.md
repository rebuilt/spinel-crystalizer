# A poly `count` dispatched in a `case` with the program's Object#count (measured, REVERTED)

Date: 2026-11-05 (iteration 691) — no source change.

## Implemented

`test_poly_string_count_object_count` needs a runtime dispatch for a
zero-argument `count` on a poly receiver whose program defines its own
`Object#count`: String/mutable-String arms raise Ruby's ArgumentError (Crystal's
`String#count` cannot compile without a set), an Array/Hash arm is the size, and
everything else answers the program's own method. A `case` at the CALL SITE (not
a helper, so the else arm can name the program's method) was emitted, gated on a
scope named `count` that is an instance method of `Object` (or a top-level def).

## Measured / reverted

The arm fired (the emitted `case` covers String/SpStr/Array/Hash), but the else
arm `count()` does not resolve: the program's `class Object; def count = "object
count"; end` is emitted as an instance method inside a `class Object` reopen, not
as a top-level function, so there is no callable `count` for the generic arm. A
receiver-typed call in the else arm is the same wall (the union has no common
`count`). Reverted; the tree is at HEAD.

## Conclusion

This shape needs the boxed/kind dispatch model: the else arm must send `count` to
the value's run-time class (`sp_box_send`), which is the value-model rung already
at the frontier's head. Note the definite-String arm from iteration 680 stands
(probe-verified, corpus-neutral).

## State

Tree at HEAD (`8339223f1`), gate green (manifest PASS, inventory PASS at 32
rows). Counts: **PASS 1,588 adopted / 1,591 expected at HEAD / DIFF 32 /
BUILDFAIL 272 adopted (273 expected) / REFUSED 7,265 adopted (7,261 expected)**.
