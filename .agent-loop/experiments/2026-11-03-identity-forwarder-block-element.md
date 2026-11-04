# 2026-11-03 (13) — a block over an identity-forwarder call binds the concrete element (1 BUILDFAIL→PASS)

## The rung

`test_array_sum_float_init` still failed after 580 with

```
ai([1, 2, 3]).sum(0.0) do |x|
  x = sp_unbox_i(<yielded>)
```

`def ai(x); x; end` is monomorphized `x : Array(Int64)` and returns that same
array, so the yielded element is an `Int64`; the block was unboxing it as an
`SpValue`.

## Where the flag came from

`cr_emit_block` decides `widen_block` (unbox the yielded value) from
`(recv_ty == TY_POLY_ARRAY && yt[0] == TY_POLY) || recv_pinned`. A debug print
showed `recv_ty = TY_INT_ARRAY` (19, concrete) but `recv_pinned = 1`:
`cr_recv_pin_kind`'s call-node branch reports the boxed carrier for a call whose
callee it believes answers a container, and it is wrong for an identity
forwarder. The emitted receiver was in fact `Array(Int64)`.

## Change

`cr_call_param_array_ty()` answers the callee parameter's type when a call's
whole body is a single read of one parameter (`def f(x); x; end`) and that
parameter is a CONCRETE array kind. When `widen_block` is on for such a receiver,
it is turned off: the call's emitted value is the parameter's own array, so the
yielded element is concrete and the binding is the identity.

## Result

`test_array_sum_float_init` is byte-identical to CRuby (**BUILDFAIL→PASS**).
Manifest delta is exactly that one program — the predicate is narrow (a single
parameter read and a concrete array parameter), so a one-program subset run is
the complete regression surface. Counts at HEAD: PASS **1,514** expected, DIFF 58,
3 rows owed; BUILDFAIL 309.
