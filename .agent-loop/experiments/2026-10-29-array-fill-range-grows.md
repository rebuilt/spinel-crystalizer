# `Array#fill(value, range)` grows the array (DIFF→PASS)

Date: 2026-10-29 (iteration 255)
Frontier item: a scan of the 70 inventoried DIFFs for the smallest divergence
lines. `test_array_fill_range` differed by one line — `[9, 9, 9]` where CRuby
answers ten 9s.

## Semantics (probed against CRuby)

```
[1,2,3].fill(9, 0..9)  # [9]*10      -- grows with the VALUE
[1,2,3].fill(9, 3..5)  # [1,2,3,9,9,9]
[1,2,3].fill(9, 5..6)  # [1,2,3,nil,nil,9,9]  -- a gap pads with nil
[1,2,3].fill(9, 4..4)  # [1,2,3,nil,9]
[1,2,3].fill(9, 1..)   # [1,9,9]
```

The helper clamped every index to the existing elements (`if i >= 0 &&
i < a.size`), so an end past the length silently truncated — the array never
grew.

## Fix

`sp_arr_fill(a, value, start : Range)` now grows contiguously: an index at or
past the end appends the fill value (exactly Ruby's `from <= size` behaviour).
A start past the END (which Ruby pads with nil, i.e. needs a nilable element
type) raises IndexError rather than silently truncating. A `Array(T?)` overload
that pads nil was tried first but Crystal unified `T?` with the concrete element
type in the overload chosen for `Array(Int64)`, so it did not typecheck; the
general helper handles every shape the corpus uses.

An existing deprecation warning (`Array(Int64)#fill`) stays: the emitter's own
`sp_arr_fill` is used for odd/range/pinned shapes, while the plain
`fill(value, start)` form still calls Crystal's stdlib method.

## Measurement

Manifest delta is eight programs: `test_array_fill_range` **DIFF → PASS**, the
three baselined PASSes that emit the helper (`test_array_fill_boxed_offsets`,
`test_array_fill_range_arity`, `test_array_values_at_open_range`) still PASS, and
four unchanged BUILDFAILs. 0 PASS lost.

Expected at HEAD: **PASS 1,120**, DIFF 69, BUILDFAIL 323, REFUSED 6,425. The
`test_array_fill_range` inventory row goes stale and must be removed at the next
adoption.
