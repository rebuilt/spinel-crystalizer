# 2026-10-27 — Range#bsearch over a one-sided Integer range

Items: `test_range_bsearch_beginless_endless` and `_int32` (BUILDFAIL,
`undefined method '>=' for Nil`, `(Int64 | Nil)`).

## Measurement

Ruby's `Range#bsearch` over an Integer range searches the SEQUENCE: a beginless
range starts at the Int64 minimum, an endless one ends at the maximum, and the
midpoint is computed so that `hi - lo` cannot overflow. Crystal's `bsearch` only
implements find-minimum over a real Enumerable, so a one-sided range compares
`Nil`, and the naive midpoint overflows.

Mode is decided by the FIRST yielded value: `true`/`false` is find-minimum,
an Integer is find-any, and a `nil` answer in find-any mode stops the search and
answers nil (measured: `(-3..).bsearch { |x| x < 0 ? 1 : (x > 0 ? -1 : nil) }`
is nil — the first attempt answered 0).

## Change

`sp_bsearch_range(lo, hi, excl) { }` with Int128 bounds (no overflow), the
find-minimum/find-any split on the first value's type, and Ruby's nil-on-nil
rule; emitted for a `bsearch` with a block on an Integer (or unknown) range.

## Result

- `test_range_bsearch_beginless_endless`: BUILDFAIL → PASS.
- `test_range_bsearch_beginless_endless_int32`: BUILDFAIL → PASS (14 lines,
  including the nil-stops-the-search case).
- Manifest 4 programs, all re-run PASS (`range_bsearch`, `range_bsearch_float`
  unchanged). Gate green.
