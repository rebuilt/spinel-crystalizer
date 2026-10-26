# 2026-10-25 — Float `Range#bsearch` uses the IEEE-754 bit pattern

- Date: 2026-10-25 (iteration 30)
- Corpus key / file: `test_issue_3067` (DIFF, core-semantics)
- Hypothesis: Crystal's `bsearch` implements only find-minimum; Ruby's dual-mode
  search needs a faithful port.
- Cheapest discriminating test: emit/build/diff the target, then fetch CRuby's
  `range_bsearch` and port the float branch.

## Evidence

Ruby's `Range#bsearch` (ruby-doc Range#bsearch, `range.c`):

```
low  = double_as_int64(beg)      # |bits|, negated for a negative float
high = double_as_int64(end)
high += 1 unless excl
low  -= 1
while low + 1 < high
  mid = ((high < 0) == (low < 0)) ? low + (high - low) / 2 : (low + high) / 2
  BSEARCH_CHECK(int64_as_double_to_num(mid))
  smaller ? high = mid : low = mid
end
```

`BSEARCH_CHECK`: a numeric 0 returns the value; a negative number searches
lower; `true` records `satisfied` and searches lower; `false`/`nil` searches
higher; other numerics compare with 0. The float endpoints are mapped to their
**bit patterns** and the search bisects the integers, which is why
`(0.0..10.0).bsearch { 4-x*x }` hits exactly `2.0` while `{ x*x-4 }` (same
range) does not — the two blocks take different branches through the integer
midpoints.

Crystal's `Range#bsearch` only implements find-minimum over values, so the
emitted program answered `2.0/0.0/0.0` where Ruby answers `nil/2.0/nil`.

## Change

A Float range (`TY_FLOAT_RANGE`) with a block and no arguments emits
`sp_bsearch_float(r.begin, r.end, r.exclusive?) { … }`, with the receiver
hoisted; the helper is appended only when used and ports the algorithm above
(`Float64#unsafe_as(Int64)` for the bits, `//` for the integer midpoint, a
`case` over `Bool`/`Nil`/`Number` for the block result). It returns `Float64?`.

## Result

- Target: DIFF → **PASS** (all six lines, including both any-mode outcomes).
- Manifest changed for exactly two programs: the target and
  `test_range_bsearch_float` (baselined PASS, re-run: stays PASS).
- 2-file subset: 2 PASS.

## Follow-up

Integer Range bsearch still uses Crystal's find-minimum; Ruby's integer branch
is a different algorithm (`bsearch_integer_range`). Not needed here.
