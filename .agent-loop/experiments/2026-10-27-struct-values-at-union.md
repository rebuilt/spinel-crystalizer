# 2026-10-27 — Struct#values_at and Struct#[] with a Float: both need the value model

Two measured attempts, both reverted.

## 1. Struct#values_at

Ruby's `Struct#values_at` truncates a Float offset, accepts Ranges, counts a
negative offset from the end, raises IndexError naming the offset out of range,
and TypeError for a non-numeric one. A generated `values_at(*idx)` method on each
pure Struct (calling the existing `to_a` and a `sp_struct_values_at` helper) was
implemented and worked for the simple cases — then failed at the program's own
last section: `x = [s, 0][0]; x.values_at(0.5)` where the mixed literal gives
`x` the Crystal type `Int64 | S`. That is union-receiver dispatch (parked), and
no corpus program completes without it. The change also touched EVERY pure
Struct's emitted body for no PASS gain, so it was reverted.

## 2. Struct#[] with a Float offset

`test_struct_index_takes_a_float` is REFUSED at its `Struct.new` line ("an
instance variable with a poly/unknown type"): the Float index read makes the
analyzer give the members a poly type. Not a spelling fix.

## Position

Every remaining cluster is value-model work: union/poly receivers and element
reads, boxed-hash merge/store widening, nilable parameter/ivar receivers, a real
Enumerator object, and the `slice` mapping (parked in BLOCKERS.md). The last
four attempts at these regressed or produced out-of-range DIFFs and were
reverted; each needs a measured prototype with a representation change, not a
turn-sized patch.

Tree clean at `5f13c7f85`; fast gate green; counts unchanged (947 / 307 / 6,613
expected).
