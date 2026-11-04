# A union receiver's split needs a union-safe size too

Iteration 636 (2026-11-04). No source change: two attempts were built,
measured, and reverted.

## Attempt A — `split` on a poly/union receiver

`v = pick(true)` is `String | Int`; `v.split(nil)` emitted raw and failed.
A gated `sp_split_any` (String arm → the existing `sp_ruby_split`, else Ruby's
NoMethodError) made the split lines compile. Manifest delta 8 programs; the
target still failed at the NEXT seam, `v.size > 100` on the same union. With
the split arm alone there was no PASS gain, and 3 REFUSED programs began to
emit (exposure).

## Attempt B — the union `size`

Extending the existing `sp_len_any` arm to `TY_POLY`/`TY_UNKNOWN` receivers made
`test_split_nil_poly_receiver` PASS, but it regressed nine baselined PASSes
(`test_call_plan_pinned_target`, `test_poly_dispatch_long_class_name`,
`test_poly_dispatch_mutated_string`, `test_poly_enumerator_size`,
`test_poly_recv_class_value_array_join`, `test_poly_recv_class_value_split_limit`,
`test_safe_nav_blockless_enumerator`, `test_safe_navigation_returns_nil`,
`test_struct_member_size_reader`) and exposed seven REFUSED programs, because
`sp_len_any` cannot answer a user object's own `size` — a poly receiver may be
one. Combined delta 47 programs, 9 PASS regressions: reverted.

## Conclusion

A union receiver's `size` needs the boxed dispatch (call the value's own method
when it is an object), not a kind switch. The durable fix is the
boxed-container/dispatch model already queued in STATE; the two attempts are
recorded here and the tree is left at HEAD.
