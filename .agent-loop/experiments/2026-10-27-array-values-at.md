# 2026-10-27 — Array#values_at with Ruby's index coercion

Items: `test_array_values_at_float_index` (`no overload matches
'Array(Int64)#values_at' with type Float64`) and
`test_array_values_at_open_range` (… with type Range).

## Measurement (CRuby 4.0.6)

```
[1,2].values_at(1.5)      # [2]      -- a Float index truncates toward zero
[1,2,3].values_at(-1.5)   # [3]
a.values_at(2..)          # the tail
a.values_at(...2)         # up to but excluding 2
a.values_at(1..9)         # [2, 3, 4, 5, nil, nil, nil, nil, nil]
a.values_at(-2..)         # the last two
a.values_at(0, 2..3)      # mixed scalars and ranges
a.fill(9, 2..)            # fills the tail
```

Crystal's `Array#values_at(*indexes)` takes Ints only and raises on an
out-of-range index instead of answering nil.

## Change

`sp_arr_values_at(a, *idx)` with `sp_values_at_one` overloads for Int, Float
(truncating, negative from the end, nil padding) and Range (beginless, endless,
exclusive, negative bounds), plus `sp_arr_fill(a, value, start : Range)` for the
fill-tail shape. A Float/other non-Int index raises Ruby's TypeError.

## Result

- `test_array_values_at_float_index`: BUILDFAIL → PASS.
- `test_array_values_at_open_range`: BUILDFAIL → PASS.
- Manifest 11 programs, all re-run: 6 PASS, 1 DIFF (unchanged), the rest
  BUILDFAIL (unchanged). The first cut renamed `out` to `acc` across the whole
  file and broke four unrelated helpers (7 PASS → BUILDFAIL); the file was
  reverted and the edits re-applied with bounded anchors, and the sweep is
  clean. Gate green.
