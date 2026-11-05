# Boxed-element dispatch: the `values()[i]` / `fetch` / bound-local interaction (measured, no source change)

Date: 2026-11-05 (iteration 710).

The frontier's top item — a call on a value read from a widened
`Array(SpValue)`/boxed hash — was measured on `test_hash_one_class_values_bounds`
(BUILDFAIL, first error `undefined method 'n' for SpValue`). Three distinct
shapes sit behind that one error, and landing only the first two does not pass
the program, so nothing was committed.

## What was measured (patches tried and reverted)

1. **`@h.values()[0].n` / `keys()[0]`** — `cr_recv_pin_kind` had no arm for a
   zero-argument `values`/`keys` on a pinned (boxed) hash, so the index read of
   it was not recognized as an element of the boxed array. Adding
   `na == 0 && (name == "values" || "keys") && cr_recv_pin_kind(receiver) == 2 →
   return 1` in `cr_recv_pin_kind` makes that read an SpValue and the call then
   emits `sp_send_any(@h.values()[0], "n")` — correct, and it changes exactly
   one corpus program's emission.
2. **`h.fetch("x").n`** — measured to be a DIFFERENT shape: the emitter's fetch
   path already UNBOXES to the analyzer type (`sp_unbox_as(w, Item).not_nil!`),
   so `cr_recv_boxed` must NOT claim a fetch as boxed (claiming it made a later
   path drop the unbox and fail).
3. **`v = h["x"]; v.n`** — a local bound from a boxed INDEX READ holds the
   SpValue (the read is not unboxed at the binding), and its calls emit typed.
   Registering such locals in `poly_elems` (as a block parameter over a pinned
   container already is) makes `v.n` dispatch, but it also changes the
   fetch-unbox decision for `w = h.fetch(…)` (`w.not_nil!.n()` — a `not_nil!` on
   an Item) because the two paths share `cr_recv_boxed`. The program then still
   fails one line later.

## Conclusion

The boxed-element method surface is one rung with three coupled facts: which
BUILTIN reads answer an SpValue (values/keys yes, fetch no — fetch unboxes),
which LOCALS hold one (bound-from-boxed-read), and how the unbox decision at a
later call is made (it currently keys on the same predicate both ways). A
correct landing needs a single "this expression's emitted value is an SpValue"
predicate with the fetch-unbox exception, then the local registration on top;
landing the pieces separately re-opens a path the other piece relies on. The
measured patch for (1) is recorded here for whoever takes the rung.

Gate: green at HEAD with no source change.
