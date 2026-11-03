# 2026-11-03 — `Enumerator#size` counts the whole collection (1 DIFF→PASS), plus two reverted attempts

## Item

`test_poly_enumerator_size`, a DIFF whose whole difference is one line:

```
f = [1, 2, 3].each
p f.next      # 1
p f.size      # CRuby 3, emitted 2
```

## Root cause (measured)

The emitter maps a blockless `arr.each` to Crystal's lazy `Iterator`
(`f = [1_i64, 2_i64, 3_i64].each()`). Crystal's `Iterator#size` on an
`Indexable::ItemIterator` counts what is LEFT after `next`, while Ruby's
`Enumerator#size` is the collection's size at any point of the walk (Ruby's
blockless `Array#each` enumerator answers `receiver.size`).

The `each_slice` enumerator in the same program (a materialized runtime
`Enumerator(T)`) already answered 3, so only the `each` case diverged — which is
why exactly one line of the program differed.

## Landed

A `size`/`length` arm that traces the receiver: when it is a LOCAL whose single
write in scope is a blockless `each` (`cr_local_single_write_value`), the arm
answers the SOURCE collection's size. The source is re-evaluated, so it must be
side-effect free: a local read with a single write, an ivar read, a literal
array or a constant. The array-kind gate keeps `Range`/`String` receivers out.

Measured: `p(([1_i64, 2_i64, 3_i64]).size)` and the program is byte-identical to
CRuby. Manifest delta is exactly that one program (DIFF→PASS), so no other
program's emission moved. Its inventory row is OWED to the next adoption (the
adopted baseline still records the DIFF).

## Reverted attempt 1 — materialize the blockless pair Enumerator

`test_with_index_enumerator` fails on `peek` for the lazy
`each_with_index` Iterator. Materializing a value-position blockless
`arr.each.with_index` into the runtime `Enumerator(Array(T))` (`size`/`peek`/
`rewind` all exist there) made `e`/`o`/`pairs` correct — but the program still
fails on a PRE-EXISTING, unrelated seam:

```ruby
seen = []
[10, 20].each.with_index { |x, i| seen << [x, i] }
```

`seen` is pinned `Array(Array(Int64))` while Crystal's `each_with_index` block
index is `Int32`, so the literal is `Array(Int32 | Int64)` and the store hits
`sp_store_any(a : Array(SpValue), x)`. Reproduced WITHOUT the materialization
(`a = []; [10,20].each_with_index { |x,i| a << [x,i] }`), so it is a block-index
typing bug (the analyzer types the index `Integer`, Crystal infers `Int32`), not
a consequence of the enumerator change. The change was reverted; only
`test_str_match_position` shows `Int32 | Int64` among the corpus build failures,
so the index fix is not a broad win either.

## Reverted attempt 2 — the SpStr call-site marking fixpoint

Not attempted for source this turn beyond the note: ordering the scan as a real
fixpoint would change marks for every forwarding chain at once; no measured
program needs it yet.

## Also measured (no change)

The fresh build-fail survey over all 306 baselined BUILDFAILs at this HEAD
reports 305 BUILDFAILs (iteration 538's `test_rescue_arms_share_a_name` is a
PASS now) with no cluster larger than 2 programs; every cluster is a boxed-
container, nil-extension or class-value rung.
