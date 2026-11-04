# 2026-11-03 (15) — a block over a concrete array receiver stops unboxing a concrete element (+1 PASS, −1 BUILDFAIL, +1 DIFF)

## Entry point

The BUILDFAIL survey on run `20261103-201552` showed a two-program cluster

```
expected argument #1 to 'sp_unbox_i' to be SpValue, not Int64
  e.g. test_array_sort_by_schwartzian: x = sp_unbox_i(__cr_elem1)
```

the same shape 581 fixed for an identity-forwarder CALL receiver, here with a
plain array PARAMETER (`arr.sort_by { |x| … }`, `arr` monomorphized
`Array(Int64)`).

## Cause

`cr_emit_block` widens (unboxes) a block parameter when
`(recv_ty == TY_POLY_ARRAY && yt[0] == TY_POLY) || recv_pinned`. `recv_pinned`
comes from `cr_recv_pin_kind`, which can carry a STALE boxing decision: for
`arr` and for the local in `test_nil_narrowing_flag_window` the analyzer type is
already the concrete `TY_INT_ARRAY`, so the emitted array is `Array(Int64)` and
the yielded element is an `Int64` — unboxing it does not compile.

## Change

`widen_block`'s pinned arm now requires that the receiver is NOT a concrete
array kind: `recv_pinned && !(ty_is_array(recv_ty) && recv_ty != TY_POLY_ARRAY)`.
A genuinely boxed carrier keeps `TY_POLY_ARRAY` and keeps its unbox. 581's
identity-forwarder rule stays (it also covers a translated CALL result).

## Result

`test_array_sort_by_schwartzian` is byte-identical to CRuby
(**BUILDFAIL→PASS**). Manifest delta is exactly two programs:
`test_nil_narrowing_flag_window` now BUILDS and differs only where `b[5] = 9` on
the array an `each_slice`/`each_cons` block answers must grow the array with nil
gaps (`[true, true, true]` against CRuby's six-element answer) — the parked
nil-extension model, the same family as `test_loop_bounded_index_read`. That is a
BUILDFAIL→DIFF step, so the next adoption must ADD
`test_nil_narrowing_flag_window nil-extension structural` to the inventory (a row
cannot be added before the baseline records the DIFF: the gate's inventory check
would call it stale).

Counts at HEAD: PASS **1,516** expected, DIFF 58 at HEAD (57 adopted + 1 new),
BUILDFAIL 308.
