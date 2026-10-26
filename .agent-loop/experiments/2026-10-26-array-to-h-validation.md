# 2026-10-26 — `Array#to_h` validation (M3 cheap-bug batch, part 1)

- Date: 2026-10-26 (driver iteration 1; loop iteration 42)
- Survey cluster: the Crystal stdlib `Enumerable#to_h` failure
  (`undefined method '[]' for Int64/Float64` at `Enumerable.element_type(self)[0]`)
  in `test_array_to_h_boxed_element_errors`, `test_array_to_h_pair_check`,
  `test_array_to_h_user_class_slot`.
- Hypothesis: one validating runtime helper for `Array#to_h` closes three
  BUILDFAILs.

## Evidence

Ruby's `Array#to_h` validates each element: a non-array raises
`TypeError("wrong element type Integer at 1 (expected array)")`, a non-pair array
raises `ArgumentError("wrong array length at 0 (expected 2, was 3)")`. Crystal's
stdlib `to_h` instead indexes the static element type (the `element_type(self)[0]`
expression), so a heterogeneous element union fails to compile, and a typed
array of arrays silently drops extra elements.

Also probed (and reverted): the "parenthesize a block-call receiver" batch from
the old STATE note. Parenthesizing does make those programs parse, but
`test_issue_3235` then DIFFs (`-0.0` vs `0.0` for `(-0.0001).round(2)`) and
`test_string_range_walk_upto` HANGs on a `"a".."zzz"` walk — the old comment in
`cr_node_is_blockcall` was right to prefer the BUILDFAIL. Reverted.

## Change

1. An array-typed receiver of `to_h` (no args, no block) emits `sp_to_h(a)`, a
   helper appended only when used:
   - non-array element → `TypeError` "wrong element type <Class> at <i> (expected array)";
   - non-pair array → `ArgumentError` "wrong array length at <i> (expected 2, was n)";
   - otherwise boxes key/value into a `Hash(SpValue, SpValue)` (the emitted
     Hash inspect override renders Ruby's `{a: 1}` short form).
   A small runtime `class TypeError < Exception` is appended with it (Crystal
   has no TypeError).
2. A `TY_POLY` receiver dispatches explicitly:
   `(case v = recv; when Array then sp_to_h(v); when SpValue then sp_to_h(v); else v.to_h; end)`,
   which keeps a user object's own `to_h` (the `Pairs` case).

## Result

12-program manifest subset: **11 PASS**; transitions vs the 879 baseline:

```
test_array_to_h_boxed_element_errors   BUILDFAIL -> PASS
test_array_to_h_nonarray_elements      REFUSED   -> PASS   (bonus)
test_array_to_h_pair_check             BUILDFAIL -> PASS
test_array_to_h_user_class_slot        BUILDFAIL -> PASS
test_hash_to_h_block_one_param         BUILDFAIL -> PASS
```

The six baselined PASSes in the subset stay PASS; the one remaining BUILDFAIL
(`test_nilclass_bool_ops_conversions`) is unchanged.

## Follow-up

`Hash#to_h` (with a block) is already handled elsewhere; `to_h` on a non-array,
non-poly receiver keeps its native path.
