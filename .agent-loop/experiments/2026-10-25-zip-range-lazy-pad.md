# 2026-10-25 — zip over a Range: lazy infinite bounds and nil padding

- Date: 2026-10-25 (iteration 5)
- Corpus key / file: `test_zip_range_stops_at_receiver` (DIFF, fixable)
- Related: `test_zip_range_word_ends` (DIFF, structural crash:overflow),
  `test_int_step_blockless_enumerator` (BUILDFAIL), both changed by the same
  emission; `test_zip_block_*` from iteration 4.
- Hypothesis: two independent causes.
  1. The blockless `Int#upto/#downto(Float)` rewrite emits `.floor.to_i`, which
     raises `OverflowError` for `Float::INFINITY` before the iterator exists.
  2. Crystal's `zip` raises `IndexError` on a Range/iterator argument shorter
     than the receiver, where Ruby pads nil; Crystal's stdlib already has the
     padding variant `zip?`.
- Cheapest discriminating test: emit/build/diff the target, plus standalone
  Crystal probes of `zip` vs `zip?` on short/endless/empty ranges and of
  `Float::INFINITY` endpoints.

## Standalone evidence

```crystal
[1, 2].zip((5..6))                 # IndexError (short range)
[1, 2].zip?((5..6))                # [{1, 5}, {2, nil}]
[1, 2].zip?((1..nil))              # [{1, 1}, {2, 2}]        (endless)
[1, 2].zip?(10.step)               # [{1, 10}, {2, 11}]      (infinite iterator)
[1, 2].zip?(3.upto(2))             # [{1, nil}, {2, nil}]    (empty)
[1, 2].zip?(Array(Int64).new)      # [{1, nil}, {2, nil}]
```

`Enumerable#zip?` pads for Indexables (`other[i]?`) and for iterators
(`Iterator#next` -> `Iterator::Stop` -> nil). `zip` is the raising variant.

## Change

1. In the blockless `Int#upto/#downto(Float)` arm, a literal
   `Float::INFINITY` endpoint no longer goes through floor/ceil/to_i:
   - `n.upto(Float::INFINITY)` -> `(n..nil)` (Crystal's endless Range),
   - `n.downto(-Float::INFINITY)` -> `n.downto(Int64::MIN)` (unreachable lower
     bound; lazy consumers stop first).
   The opposite infinities are empty in Ruby and keep the existing path (they
   raise here exactly as before).
2. In the blockless `zip` arm, emit `zip?` instead of `zip` when an argument is
   a Range or an Enumerator/iterator (the shapes whose length Ruby may exceed
   the receiver). An all-Array call keeps the concrete `zip`, since `zip?`
   would widen every element to nilable; an unknown/user argument (e.g. the
   `to_ary` object in `array_op_to_ary_typed`) keeps its existing path rather
   than turning into a new build error.

## Result

- Target: DIFF → **PASS**.
- `test_zip_range_word_ends` also DIFF → **PASS** (huge endpoints and endless
  ranges now go through the same lazy/padded shape).
- `test_int_step_blockless_enumerator` BUILDFAIL stays BUILDFAIL.
- Iteration-4 zip programs re-run unchanged: `zip_block_tuples` PASS,
  `zip_block_unrelated_method` PASS, `zip_block_nil_elem` DIFF (structural).
- 7-file zip subset: 4 PASS, 1 DIFF, 1 BUILDFAIL, 1 REFUSED; no PASS moved.
- Emissions changed for exactly three programs:
  `zip_range_stops_at_receiver`, `zip_range_word_ends`,
  `int_step_blockless_enumerator`.
- Manual probe: endless `upto`, endless descending `downto`, short ranges,
  empty range, endless range, multiple range arguments — all byte-identical to
  CRuby. One pre-existing unrelated divergence surfaced: a *RangeWith* the
  float endpoint written directly (`(10..Float::INFINITY).first(3)`) still
  emits the wrong shape; that path is untouched here and no corpus test
  exercises it.

## Conclusion: keep

Both changes are narrow and share the Ruby semantic: a Range/iterator argument
is read only as far as the receiver needs, and a shorter one pads nil.
`zip?` is the stdlib form for exactly that, so no runtime helper is needed.

## Follow-up

Direct float-endpoint ranges (`(10..Float::INFINITY)`) are a separate emitter
path; if a corpus test appears, route them through the same lazy shape.
