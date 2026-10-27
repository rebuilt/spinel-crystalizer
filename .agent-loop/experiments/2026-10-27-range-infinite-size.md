# 2026-10-27 — Range#take and Range#size with an infinite end

Item: `test_range_size_infinite_local` (BUILDFAIL, `undefined method 'take' for
Range(Int64, Float64)`).

## Measurement

Ruby answers `(2..Float::INFINITY).take(4)` with `[2, 3, 4, 5]` and
`(1..Float::INFINITY).size` with `Infinity`; `(5..).size` is also `Infinity`.
Crystal has no `Range#take` (its `first(n)` is the same answer), and its
`Range#size` converts the end to Int64, so the emitted program raised
`Arithmetic overflow` at `(1..Float::INFINITY).size`.

## Change

- `take` → `first` also for a Range receiver (the Array arm already existed).
- `sp_range_size(r)`: an endless (`end.nil?`) or infinite-Float end answers
  `Float64::INFINITY`, otherwise `r.size`. Emitted for every `Range#size`/
  `length`, guarded by `uses_range_size`.

## Result

- `test_range_size_infinite_local`: BUILDFAIL → PASS.
- `test_range_unbounded_bounds`: DIFF (`crash:overflow`) → PASS — the same
  overflow from the same infinite-end materialization.
- 6 programs changed; all re-run: 4 PASS, 1 DIFF (`test_int_min_range_begin`,
  unchanged), 1 BUILDFAIL (`test_range_one_sided_queries`, unchanged).
- The `test_range_unbounded_bounds` inventory row is left in place until the
  next full corpus run (the inventory check validates against the committed
  baseline); drop it when that run is adopted.
- Gate green.
