# A nilable getter's maybe-nil receiver, and the lazy-init assert (no source change)

Date: 2026-11-05 (iteration 678) — two candidates measured, neither landed.

## Context

Both remaining `undefined method '<<' for Nil` BUILDFAILs have a nilable
receiver at a non-nil-safe use:

* `errors().<<("…")` — `errors` is an inherited getter
  (`def errors; @errors = [] if @errors.nil?; @errors; end`) whose emitted type
  is `Array(SpValue) | Nil` because Crystal cannot narrow the ivar;
* `h[:k].<<("!")` — a hash element read.

## Candidate 1: extend `cr_emit_recv`'s maybe-nil assert to containers

`cr_call_may_nil`-based asserts ran only for an object-typed call receiver; the
gate was widened to array/object-array/hash and then to `TY_POLY_ARRAY`/`TY_POLY`.
Measured: the assert still did not fire — the callee lookup for a BARE call to an
INHERITED getter (`errors` defined on the parent, called from the child) does not
find the callee scope, so `cr_call_may_nil` returns 0. Reverted.

## Candidate 2: assert the lazy-init getter's own tail read

`cr_body_lazy_inits` recognises `@n = <v> if @n.nil?` in a body and the tail read
of `@n` then takes `.not_nil!`, making the getter's return type `T` instead of
`T?`. Measured: the getter emitted correctly (`@errors.not_nil!`), and the
program's NEXT error is the push into the boxed element —
`no overload matches 'Array(T)#<<(value : T)'` — because the receiver is a CALL
whose value is a pinned `Array(SpValue)`, and the boxed store machinery
(`cr_recv_pin_kind`) does not see through a getter call. Manifest delta: exactly
one program, no status change. Reverted (neutral change, extra complexity).

## Conclusion

The two `<<`-on-nil programs need (a) a bare-call callee lookup through the class
chain for `cr_call_may_nil`, AND (b) the boxed-element store seen through a
getter call — i.e. the boxed-container model again, not a standalone assert.

## State

Tree at HEAD (`e66cf0cb0`), gate green (manifest PASS, inventory PASS at 32
rows, ledger agree=107 refuse=19 diverge=2). Counts unchanged:
**PASS 1,583 / DIFF 32 / BUILDFAIL 275 / REFUSED 7,267**.
