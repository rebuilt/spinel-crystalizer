# The lazy-init getter push is a multi-seam rung (iteration 797, 2026-11-06)

## Item

`test_ivar_lazy_init_push_via_inherited_getter`
(`undefined method '<<' for Nil (Array(...) | Nil)`).

## Measured

The getter `def errors; @errors = [] if @errors.nil?; @errors; end` on Base has
`ret_obj_may_nil=9`; `@errors` is pinned `Array(SpValue)` (the empty-literal
pin) and declared `Array(SpValue)?`. The push `errors << msg` is emitted by a
path that neither asserts the non-nil the lazy-init guarantees nor boxes the
element (`Array(SpValue) << String`).

A first arm (bare getter, tail ivar read, a lazy-init if, the empty pin) fired
and emitted `errors().not_nil! << sp_box(arg)` — that seam closed — but the
program then failed on `f.errors.length`: the emitter routes the `.length` of
the boxed-array getter through `sp_send` (a call on a widened receiver), which
`Array(SpValue)` does not answer. So the rung needs, in one model:

1. the bare-getter boxed-array push (assert + box), and
2. the boxed-array reader dispatch (`length`/`size`, ...) on the same getter
   result.

The two must agree on how the getter's result is classified (`cr_recv_boxed`
is true for the push path but the boxed-call arm then emits `sp_send` for a
CONCRETE Array(SpValue), which cannot answer it). Parked until the
boxed-container read model lands as a unit; the partial arm was reverted.
