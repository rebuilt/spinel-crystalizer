# each_with_object seed widening + the boxed element read family

Date: 2026-11-12 · iteration 948 · item: `test/each_with_object_seed_widens`

## Hypothesis

`errs.each_with_object([1]) { |e, acc| acc << e }` keeps the accumulator
`Array(Int64)` from its seed, so the foreign push is a build error
(`no overload matches 'sp_store_any' with types Array(Int64), AppError`).
Ruby widens the seed in place. The accumulator pin in `cr_emit_block`'s
accumulator arm only fires for an EMPTY literal seed (`cr_pin_flow_kind` answers
0 for `[1]`), so nothing widens.

## Measurement

Hand patch on the emitted program (three rounds), each built with
`crystal build --release` and diffed against CRuby's stdout:

1. Box the three widening seeds (`([sp_box(1)] of SpValue)`) and route each
   accumulator push through the boxed store:
   * `acc.<<(e)` with a String push still failed — the accumulator parameter
     was NOT pinned, so `<<` emitted the native `Array(SpValue)#<<`. With the
     pin (sp_store_any) it compiled.
   * remaining diff: `[SpValue, SpValue, SpValue]` and
     `[1, #<AppError: a>, #<AppError: b>]`.
2. `.class` on a boxed element → `sp_class_of_boxed` (the existing gated
   helper). First line then agreed.
3. `x.is_a?(AppError)` on a boxed element is statically false in Crystal
   (the static type is SpValue) and the true branch's `x.message` is a runtime
   `ArgumentError` from `SpBox#sp_send` (a per-class arm carries only the
   program's own methods). With `sp_boxed_isa` plus an exception-message reader
   the whole program is byte-identical to CRuby.

Conclusion: the seed side is one rule; the READ side of a widened seed is the
existing boxed-element dispatch, which needed three additions (is_a?, message,
and the poly_elems exemption that lets a block parameter over a pinned array
reach the seam at all).

## Landed

* `cr_acc_seed_widens` (+ the arm in `cr_scan_pin_flow`): a non-empty literal
  seed whose accumulator receives a push of a foreign kind takes the boxed
  carrier at its own literal (`arr_box_lits`) and its accumulator is pinned in
  `poly_arrays`; the local bound to the call's answer is pinned too, so the
  result's element reads are SpValues. The fits rule reuses
  `cr_lit_push_needs_lift`, so `[2, 3].each_with_object([1]) { |e, acc| acc << e * 10 }`
  keeps its concrete `Array(Int64)` (and `n.sum` works).
* a boxed `is_a?`/`kind_of?` arm through the gated `sp_boxed_isa`.
* a boxed `message` arm through the gated `sp_boxed_message` (Ruby's
  `Exception#message` is its `to_s`).
* `poly_elems` exempts the poly-parameter refusal: a block parameter BOUND to a
  pinned container's element is an SpValue at run time.

## Result

Manifest delta exactly two programs (the target and `test_issue_3154`, whose
seed the same rule now widens); the target BUILDFAIL→PASS byte-identically, no
new DIFF. A 20-program subset over the earlier (pre-narrowing) delta reported
4 gains and 0 regressions; the final delta's two programs re-ran with
`test_issue_3154` still BUILDFAIL at its next seam.

Residual: `sp_send_any`'s SpObject arm is checked before anything else, so a
boxed EXCEPTION reaches `SpBox#sp_send` -> `sp_box_send`; a `message` arm placed
there must use a `case … when Exception` form, because a union with no
Exception member makes `unless r.is_a?(Exception); …; r.message` a compile
error (measured: `test_bundle_classd_51` died at
`sp_box_send`/`message.to_s` with `undefined method 'message' for T_…Holder`).
