# 2026-10-28 — `sort_by` lowered to Ruby's stable Schwartzian with the comparator

## Item

`test_array_sort_by_schwartzian` failed *inside Crystal's stdlib*
(`number.cr:233`, `Number#<=>` instantiated with `Int64 | String`) because
`pairs.sort_by { pair[0] }` emits Crystal's native `sort_by`, whose key
comparison has no union definition. Ruby's `sort_by` is a stable Schwartzian
transform: the key block runs once per element in input order, equal keys keep
input order, and an incomparable key pair raises `ArgumentError`.

## Probe

Standalone first (`/tmp/exp/sb/p.cr`): the helper

```crystal
def sp_sort_by_any(a : Array(E), &block : E -> K) : Array(E) forall E, K
  a.map_with_index { |e, i| {block.call(e), i, e} }
   .sort { |x, y| r = sp_cmp_any(x[0], y[0]); r != 0 ? r : (x[1] <=> y[1]) }
   .map { |t| t[2] }
end
```

answers Ruby on all four cases the test pins: array keys `[[0,5],[1,1],[1,2]]`,
string keys `["a","bb","ccc"]`, mixed-pair keys `[["a",1],["a",2],["b",2]]`, the
one-call-per-element log `[5,3,1,4,2]`, and the raise for incomparable keys.
`map_with_index` (not `each_with_index.map`, which is an Iterator in Crystal and
has no `sort`) is what makes the chain type-check.

The key comparator also needed an **Array arm** — Ruby's `Array#<=>` compares
element-wise and stops at the first difference, which is exactly the multi-key
idiom (`sort_by { |s| [s.length, s] }`); without it the helper raised on any
array key.

## Trigger

Every array receiver (`ty_is_array` / obj-array / `poly_array`) with a block and
no user `sort_by`. The first version gated on `poly_array` only, and
`test_sort_by_array_key` still failed: its receiver is `Array(String)` while the
*key* is `Array(Int32 | String)`, so the union sits in the key, not in the
receiver.

## Result

- `test_sort_by_array_key` **PASSes**;
- `test_array_sort_by_schwartzian` gets past the stdlib failure and now stops at
  its next seam (`p(ident(Array(SpValue).new))` — an empty array reaching a
  parameter specialized to `Array(Int64)`, the boxed-container boundary), so it
  stays BUILDFAIL.

Measured over the 320-program BUILDFAIL list: **4 PASS / 0 DIFF / 6 REFUSED /
310 BUILDFAIL**. Four baselined-PASS programs whose emission changed
(`amp_sym_in_string_literals`, `enum_window_of_window`, `sort_by_with_index`,
`str_array_sort_by`) were re-run: **all four still PASS**. The one baselined
DIFF in the manifest diff (`dir_handle_objects`) is still DIFF.

Manifest diff: 13 programs (all the corpus programs with an emitting `sort_by`,
plus `test_issue_3081` whose `<=>` fold landed last iteration).

Expected adopted-relative counts: **PASS 1,016**, DIFF 71, BUILDFAIL 317,
REFUSED 6,536.
