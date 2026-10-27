# 2026-10-27 — poly-dispatch prototype: the seam exists, the trigger does not

Item: the 11 boxed-ivar follow-ups (`undefined method 'name'/'<<'/"*"' for
SpValue`), i.e. a call whose receiver is a boxed value of unknown class.

## What the runtime already has

`SpObject` is an abstract class; `SpBox(T) < SpObject`; both define

```crystal
def sp_send(name : String, args : Array(SpValue)) : SpValue
```

and `SpBox#sp_send` hands off to the emitter's generated per-class
`sp_box_send(self, name, args)`. So a call site that reaches
`v.raw.as(SpObject).sp_send(...)` dispatches correctly, and `SpBox#[](i)` exists
too (which is what `@lut[:x]` needs).

## Prototype

A `sp_send_any(v, name)` helper (dispatch when `raw` is an `SpObject`, else
Ruby's ArgumentError) plus a call-site arm for a no-argument call on a receiver
that `cr_node_is_spvalue` recognises, guarded to poly/unknown static type and
excluding the names SpValue answers itself.

## Measurement

The arm never fires for `first.record().name()`: `cr_node_is_spvalue(record())`
is false, because `cr_scan_returns_boxed` only registers a method whose return
path `cr_returns_spvalue` accepts — and that function handled CallNodes only, not
a bare ivar read. Adding the leaf fallback
(`return cr_node_is_spvalue(g, e);`) still did not register `record`'s boxed
`@record`, so the remaining gap is inside `cr_node_is_spvalue`/`cr_ivar_type`
for an ivar declared `SpValue` with a poly analyzer type. Both changes reverted.

## Next probe

Print `cr_ivar_type(g, "@record")`, `cr_is_poly(...)` and
`cr_pin_has_ivar(&g->poly_ivars, read)` for that read, then fix the predicate;
the call-site arm and the helper are ready and measured.

Tree clean; fast gate green; counts unchanged (966 / 313 / 6,588 expected).
