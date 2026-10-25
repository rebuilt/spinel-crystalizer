# 2026-10-25 — `Array#zip` with a block: nil padding and the solo pair Array

- Date: 2026-10-25 (iteration 4)
- Corpus key / file: `test_zip_block_unrelated_method` (DIFF, fixable)
- Related programs inspected: `test_zip_block_nil_elem` (DIFF, structural),
  `test_zip_block_tuples` (PASS), `test_zip_range_stops_at_receiver` (DIFF),
  `test_zip_range_word_ends` (DIFF).
- Hypothesis: the two failures in the target are independent of the unrelated
  `Other#zip` method (that part already prints `:other`):
  1. Crystal's `Enumerable#zip` **raises** (`IndexError`, stdlib
     `enumerable.cr:2228`) when an argument Array is shorter than the receiver;
     Ruby pads the missing positions with nil.
  2. Crystal's zip block sees a `Tuple`; Ruby's sees the pair `Array`, so
     `p tuple` would print `{1, nil, nil}` even after the crash is gone.
- Cheapest discriminating test: standalone Crystal program with a padded
  argument and a solo block param, plus emit/build/diff of the target.

## Standalone evidence

```crystal
a = [1_i64, 2_i64]
p a.zip(Array(Int64).new)            # Index out of bounds (IndexError)
p a.zip(pad(Array(Int64).new, 2))    # [{1, nil}, {2, nil}]
p a.zip(pad(...)).map(&.to_a)        # [[1, nil], [2, nil]]
p a.zip(pad(...)).map(&.to_a).each { |t| p t }  # [1, nil] / [2, nil], value nil
```

`Enumerable#each` answers nil in Crystal, which is exactly Ruby's
`zip`-with-a-block value, and a `break` in the block escapes with its value in
both languages — so the rewrite needs no `; nil` and no break carve-out.

## Command / change

In `cr_emit_call_special` (plus `cr_block_single_required_param`): when `zip`
has a **single required block parameter**, an Array receiver and only Array
arguments, emit

```crystal
(__sp_zip_rN = <receiver>
 __sp_zip_rN.zip(sp_zip_pad(<arg>, __sp_zip_rN.size), ...).map(&.to_a).each do |param|
   ...
 end)
```

The receiver is hoisted so it is evaluated once; each argument is padded to the
receiver's length with `sp_zip_pad` (a helper appended to the program **only
when used**, so no other program's output changes); each yielded Tuple is
converted to Ruby's pair Array before the block. A two-parameter block keeps
Crystal's auto-splat, a Range argument keeps its own (still broken) arm, and a
user-defined `zip` on the receiver's class is never rewritten.

`sp_zip_pad` copies `min(size, n)` elements — a longer argument is not copied
past the receiver length (my first version raised on `[1,2].zip([3,4,5])`; the
probe caught it).

## Result

- Target: DIFF → **PASS** (`:other`, `[1, nil, nil]`, `[2, nil, nil]`).
- Manual probe: longer arguments, several arguments, empty receiver, `break`,
  value position — byte-identical to CRuby.
- Emission manifest changed for exactly three emitted programs:
  - `test_zip_block_unrelated_method` (target, DIFF→PASS),
  - `test_zip_block_tuples` (baseline PASS, re-run: **stays PASS**),
  - `test_zip_block_nil_elem` (baseline DIFF, re-run: **stays DIFF** — its nil
    element representation is the separate structural gap).
- 5-file zip subset: 2 PASS, 3 DIFF; no PASS regression.
- No other emitted program changed (manifest is per-program).

## Conclusion: keep

The rewrite matches Ruby on the parts this test measures without touching the
Range arm or the 2+-parameter auto-splat. It also improves the solo-param shape
generally (Ruby pair Array rather than Crystal Tuple) at the cost of the
`.map(&.to_a)` intermediate for these calls.

## Follow-up

`test_zip_range_stops_at_receiver` still needs a lazy Range zip (the emitter
materializes the range before the call, and our branch declines non-Array
arguments on purpose).
