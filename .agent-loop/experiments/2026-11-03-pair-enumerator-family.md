# 2026-11-03 — the pair-Enumerator family: Int64 index, materialized value, eager map (+2 PASS)

Frontier item: the block-index typing bug measured in iteration 543 as the
blocker for the blockless pair Enumerator, plus the materialization itself.

## The three pieces, each measured

### 1. The `each_with_index` block index is an Integer (not Int32)

Crystal's `*_with_index` yields its index as **Int32**, while Ruby's index is an
Integer and the analyzer types the block parameter `TY_INT`. The mismatch is
visible only where the Crystal type is INFERRED, e.g. a value that embeds the
index:

```ruby
a = []
[10, 20].each_with_index { |x, i| a << [x, i] }
```

`a` is pinned `Array(Array(Int64))`, but the literal is `Array(Int32 | Int64)` and
the store hits `sp_store_any(a : Array(SpValue), x)`. `cr_emit_block` now binds
the second parameter of a 2-parameter `each_with_index`/`with_index` block as a
synthetic `__spwiN` and opens the body with `i = __spwiN.to_i64`. Blast radius:
35 programs re-emitted, and a corpus run over exactly those programs compared
every verdict with the adopted baseline: **0 transitions** (23 of them are
baselined PASSes).

### 2. A blockless pair chain in VALUE position is a materialized Enumerator

`e = [10, 20, 30].each.with_index` then `e.peek` / `e.size`: Ruby's blockless
form is a first-class `Enumerator` whose `size` is the pair count and which has
`peek`/`rewind`. The emitter used Crystal's lazy `each_with_index` Iterator, which
answers a remaining count and has no `peek`. The arm materializes a value use
that is NOT the receiver of another call (checked with `g->parent`):

```crystal
Enumerator.new(arr.each_with_index(off).map { |x, i| [x, i.to_i64] }.to_a)
```

A CHAIN (`.to_a`, `.map { }`, `.select { }`) keeps the lazy spelling, because a
Tuple auto-splats in a later block and the runtime Enumerator's element (an
Array) does not.

### 3. `Enumerator#map` is EAGER

`[10, 20].each.with_index(1).map { |x, i| [i, x] }` prints an Array of pairs in
Ruby; Crystal's lazy `Iterator#map` answers another Iterator, which `p` renders
as the iterator object. A `map`/`collect` block whose receiver is a blockless
pair chain now emits the chain, the block and `.to_a`, binding the block as a
pair chain so its index takes the Int64 conversion from piece 1.

## Result

Measured over every program whose emission changed (37 programs, 36 manifest
rows):

- `test_with_index_enumerator` **BUILDFAIL→PASS**
- `test_enumerator_with_index_gc` **DIFF→PASS**
- 0 regressions (both are gains; every other changed program keeps its verdict,
  including all baselined PASSes).

Both inventory rows are owed to the next adoption (this one and iteration 543's
`test_poly_enumerator_size`).

## Residual (measured, not fixed)

`select`/`reject` on a blockless pair chain stay lazy; for those Ruby also
answers an Array of pair ARRAYS, which would need the same `.to_a` plus a
tuple→array conversion. No corpus program uses that shape, so it is left as is
rather than emitted unmeasured.
