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

## Second measurement (iteration 133): the trigger was the missing piece

`cr_node_is_spvalue` did not claim a poly **ivar** read (only poly locals and
container elements did), so `record()` — whose tail is a boxed ivar — was never
in `returns_boxed` and the dispatch path never fired. Three changes measured:

1. `cr_recv_boxed`: a poly ivar the class assigns in `initialize` is an SpValue
   read (an ivar the class never assigns is `T?`, excluded — without that
   `test_uninit_ivar_returns_nil` went PASS→BUILDFAIL on `sp_send` for `SpValue?`);
2. `cr_returns_spvalue`: the leaf fallback `cr_node_is_spvalue(g, e)`;
3. the call-site arm/helper from above (the pre-existing dispatch path then
   covers the shapes).

Result over the manifest (19 programs): **5 gains** —
`implicit_alloc_site_holder_{poly_array,shared_method,specialization}` and
`hash_one_class_values` (BUILDFAIL→PASS) plus `poly_to_s_base_user_to_s` — and
**no PASS regressions**, but **1 REFUSED→DIFF**: `strbuf_object_return_boxed`
dispatches `<<` on a boxed plain `String` (no SpBox arm; the mutable-string
representation is the parked rung). A targeted `<<` refusal fixes the DIFF but
then refuses `test_string_returned_arg_stored_unaffected`, which PASSES.

So the rung is one mutable-string fix away; it cannot land while the DIFF is
un-inventoriable (the inventory validates against the adopted baseline) and a
blanket `<<` refusal costs a PASS. Reverted; tree clean.

## Third measurement (iteration 135): the fix works but needs a runtime edit

`strbuf_object_return_boxed` boxes a PLAIN String; a String is a `Raw` member, so
the value never reaches an `SpBox(String)` arm — it lands in
`sp_scalar_send`, whose `case` has no `<<`. Measured fix (works, the program then
PASSes): an `when "<<"` arm in `sp_scalar_send` answering
`sp_box(v + sp_unbox_s(args[0]))` for a String raw and Ruby's ArgumentError
otherwise.

But `sp_scalar_send` is part of the UNCONDITIONAL runtime, so this one-line fix
changes the emitted hash of **all 1,351 emitted programs** (the manifest diff
becomes the whole corpus). Validating it therefore needs the driver's full
corpus run — out of scope for a turn ("do not run the full corpus"). An
emitter-side alternative (track the value as SpStr) is the parked mutable-string
rung.

So the dispatch rung is blocked either way:
- without the runtime fix: one REFUSED→DIFF (un-inventoriable until a full run);
- with it: a runtime edit whose validation is a full corpus run.

Reverted; tree clean; fast gate green; counts unchanged (966 / 313 / 6,588).

## Landed (iteration 136)

Applied together: the trigger (`cr_recv_boxed` claims a poly ivar the class
assigns), the `cr_returns_spvalue` leaf, the no-argument `sp_send_any` arm, and
the `sp_scalar_send` `<<` arm (a boxed plain String is a `Raw` member, so it
never reaches an `SpBox(String)` arm).

Validation: the runtime edit moves every emitted hash by construction (1,351
hashes), so the subset was chosen to cover the blast radius: **all 136 baselined
PASS programs whose source contains `<<`** plus the 19 programs the rung moves —
153 programs, **143 PASS, 10 pre-existing BUILDFAIL, 0 regressions**, with 6
gains:

```
hash_one_class_values              BUILDFAIL -> PASS
implicit_alloc_site_holder_poly_array      REFUSED -> PASS
implicit_alloc_site_holder_shared_method   REFUSED -> PASS
implicit_alloc_site_holder_specialization  REFUSED -> PASS
poly_to_s_base_user_to_s                   REFUSED -> PASS
strbuf_object_return_boxed                 REFUSED -> PASS
```

The full corpus run (the driver's) is what re-baselines the manifest/ledger.
