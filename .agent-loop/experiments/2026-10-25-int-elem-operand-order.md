# 2026-10-25 — `int_elem_operand_order` is nil-extension, not operand order

- Date: 2026-10-25 (iteration 24)
- Corpus key: `test_int_elem_operand_order` (operand-order / fixable)
- Hypothesis: the emitter reordered a non-commutative operand.
- Cheapest discriminating test: emit/build/diff the target and read where it
  stops.

## Evidence

The emitted program dies before the first `show` block:

```
a = [1_i64]
a[3_i64] = 2_i64          # Index out of bounds (IndexError)
```

Ruby grows `a` to `[1, nil, nil, 2]`; every later read then either takes a
number (`a[0]`, `a[3]`) or a nil (`a[1]`, `a[5]`), and the nil read must raise
`NoMethodError: undefined method '+' for nil` after the right operand has run.
The test's *stated* point (evaluation order) is real, but it is downstream of
the missing representation: Crystal's `Array(Int64)` cannot hold nil, and the
emitter's concrete store path raises on the gap instead of growing.

The analyzer does mark such slots (`nullable_int_elem` / `obj_elem_may_nil`);
the Crystal emitter does not read those marks anywhere (grep: no uses).

## Same gap elsewhere

`array_gap_is_nil`, `multi_assign_array_underfill`, `zip_block_nil_elem` and
`test_loop_bounded_index_read` all hit the same nil-extension representation.
`loop_bounded_index_read` is also currently filed fixable; it should be triaged
with this row.

## Conclusion: reclassify structural, park in BLOCKERS

The row is now `nil-extension / structural`: it needs `Array(T?)` element
arrays with nil-aware stores/reads and a dynamic operator path for nil reads.
`BLOCKERS.md` records the unblock experiment (emit nilable element arrays for
the analyzer's marked slots, measure against the gap/underfill/zip subset).
No source changed.
