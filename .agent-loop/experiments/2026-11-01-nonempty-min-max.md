# 2026-11-01 — min/max on a non-empty literal keep the element type (1 PASS)

## Item

`test_issue_3319_comparable_mixed_sort`:

```ruby
shapes = [Rectangle.new(3), Circle.new(1), Rectangle.new(2)]
p shapes.min.area
```

The literal is `Array(Rectangle | Circle)`, but the min/max arm routes every
poly/union array through `sp_arr_min`/`sp_arr_max`, which BOX the answer
(`SpValue`) to represent Ruby's nil on empty. `.area` then failed
(`undefined method 'area' for SpValue`).

## Change

In the array min/max arm, when the receiver is a local whose ONLY write in its
scope is a non-empty array literal and it is not a boxed carrier
(`cr_recv_pin_kind != 1`), emit Crystal's native `recv.min?.not_nil!` /
`recv.max?.not_nil!`. A non-empty literal can never answer Ruby's nil, so the
assert is exact and the element type (the user-class union) survives.

The first cut used only the literal's non-emptiness and regressed the baselined
PASS `test_empty_array_pop_shift_minmax_nil` (`b = [3.5]; b.pop; b.max` is
empty at the read): `cr_local_binds_nonempty_array` now rejects a local that any
later call drains or replaces (`pop`, `shift`, `clear`, `delete*`, `reject!`,
`select!`, `filter!`, `keep_if`, `slice!`, `replace`, `compact!`, `uniq!`).

## Result

Manifest delta is 6 programs: `test_issue_3319_comparable_mixed_sort`
BUILDFAIL→**PASS** (byte-identical to CRuby on all six lines); four baselined
PASSes (`test_array_sample_min_max_mutates_element`,
`test_empty_int_array_min_max`, `test_int_array_rotate_window`,
`test_sort_mixed_type_raises`) stay PASS; `test_array_push_value_poly_elem`
keeps its BUILDFAIL status with changed emission. No baselined PASS changed
status; no new DIFF. Agent gate green; ledger agree=107 refuse=19 diverge=2.

## Conclusion

Land it. Expected at HEAD: **PASS 1,366**, BUILDFAIL 339, REFUSED 7,347.
