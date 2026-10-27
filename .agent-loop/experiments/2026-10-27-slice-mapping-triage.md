# 2026-10-27 — Array/String#slice → [] measured, not landable yet

Item: the `slice` refusal (22 programs refused with "Crystal has no slice;
index with [] or a range instead").

## Attempt

Ruby's `Array#slice`/`String#slice` are exactly `[]` for one index or a
start+length. The refusal was narrowed to Hash receivers and `cr_emit_index_call`
normalised `slice` to `[]` for a concrete Array/String receiver.

## Result (measured over the 22 refused programs)

```
PASS 1   (test_string_slice_range)
DIFF 2   (test_array_literal_range_past_end, test_array_slice_start_oob_nil)
REFUSED 17 (refused for a different construct too)
```

The two DIFFs are the **out-of-range nil** answers: `a.slice(4..).nil?` and
`a.slice(start, len)` with `start` outside `[-len, len]` must answer nil, and the
emitted form answered something else. Converting a named REFUSED into a
wrong-answer DIFF is the direction this backend must not take, so the change was
reverted.

## Next attempt

Start from those two programs: make the index arm's nilable decision fire for a
`slice` call (the `[]?` form) — the same `g->nil_ok`/`nilable` logic that
`a[4..]` already uses — then re-run the 22 and require zero new DIFFs before
landing.

Tree reverted to `35fd0a725`; fast gate green; no counts change.
