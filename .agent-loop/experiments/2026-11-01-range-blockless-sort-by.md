# A blockless `Range#sort_by` enumerator

Date: 2026-11-01 (iteration 440).

## Question

`test/range_blockless_sort_by_enumerator.rb` (BUILDFAIL at 1,384 PASS expected):

```ruby
p (10..11).sort_by.to_a
p (10...13).sort_by.entries
p (10..11).sort_by.to_a { |x| -x }
p (10..11).sort_by.size

e = (1..3).sort_by
p e.class
p e.to_a
p e.each { |x| -x }
p (1..3).sort_by.with_index { |x, i| -i }
p (1..3).sort_by { |x| -x }
```

CRuby:

```
[10, 11]
[10, 11, 12]
[10, 11]
2
Enumerator
[1, 2, 3]
[3, 2, 1]
[3, 2, 1]
[3, 2, 1]
```

The emitter passed `sort_by` through raw. Crystal's `Range` has no `sort_by`
at all (`sort`/`sort_by` live on `Indexable`, not on the Enumerable face a
Range exposes), so both the blockless and the block form were build errors.

## Measurement 1: what Crystal supports

```crystal
p (10..11).sort_by { |x| -x }   # Error: undefined method 'sort_by' for Range
p (10..11).sort { |a,b| b<=>a } # Error: undefined method 'sort' for Range
p (10..11).select { |x| true }  # ok
p (10..11).each.to_a            # ok (Crystal's blockless each is an Iterator)
```

So the `Range#each` no-block model already in the backend ("materialize the
element array so chaining works") is the precedent: a Ruby Enumerator over a
Range is represented eagerly.

## Measurement 2: does an eager model reproduce every line?

Hand-written prototype (`/tmp/exp/rng-sortby/proto.cr`), built and run:

```crystal
p_((10_i64..11_i64).to_a.sort.to_a)                       # [10, 11]
p_((10_i64...13_i64).to_a.sort.to_a)                      # [10, 11, 12]
p_((10_i64..11_i64).to_a.sort.to_a)                       # [10, 11]
p_((10_i64..11_i64).to_a.sort.size)                       # 2
e = (1_i64..3_i64).to_a.sort
p_(SpClassName.new("Enumerator"))                          # Enumerator
p_(e.to_a)                                                 # [1, 2, 3]
p_((1_i64..3_i64).to_a.sort_by { |x| -x })                 # [3, 2, 1]
p_(((1_i64..3_i64).to_a.each_with_index.to_a.sort_by { |x, i| -i }.map { |p| p[0] }))
p_((1_i64..3_i64).to_a.sort_by { |x| -x })                 # [3, 2, 1]
```

Byte-identical to the expected output. Two semantics were confirmed in CRuby
first, because both are surprising:

- `Enumerator#to_a` IGNORES a block (the enumerator drives `sort_by` with
  none): `e.to_a { |x| -x }` is `[10, 11]`, not `[-10, -11]`.
- `sort_by.with_index { |x, i| ... }` sorts by the BLOCK's answer and answers
  the sorted elements: `-i` gives `[3, 2, 1]`.

The second is already handled by the stored-enumerator desugar
(`desugar_stored_enum_each_at` + `desugar_hash_iter_with_index`), which the
previous rung landed: `e.each { }` is rewritten to the stage call with a
block, so the only emitter change needed is the stage call itself.

## Measurement 3: `to_a(&)` maps in Crystal

```crystal
p (10_i64..11_i64).to_a.sort.to_a { |x| -x }   # [-10, -11]  (Ruby: [10, 11])
```

Crystal's `to_a(&)` maps; Ruby's `to_a` has no block parameter and ignores one.
So the block has to be dropped, not merely spelled differently. (The emitter
already drops it for an Array-typed receiver; the `sort_by` call is not one.)

## Implementation

- `cr_emit_call`: `sort_by` with zero arguments on a `TY_RANGE` (or a
  `RangeNode`) receiver emits `(recv).to_a.sort` blockless and
  `(recv).to_a.sort_by { }` with a block; a user-defined `sort_by` is left alone.
- `to_a`/`entries` with a block whose receiver is that call (directly, or a
  local bound to it) emits the receiver alone, dropping Ruby's ignored block.
- The render-position `.class` arm answers `SpClassName.new("Enumerator")` for
  a local whose single write is that call (through the `( __enum_src = recv;
  __enum_src.sort_by )` parentheses the stored-enumerator desugar wraps it in),
  because the value is the materialized sorted Array.

## Result

Manifest delta is exactly 1 program (the target): it was already emitted as a
BUILDFAIL, and no other corpus program calls `sort_by` on a Range. A targeted
run of 157 programs (every top-level test whose source mentions `sort_by`, plus
the Range-walking tests) gives exactly one transition,
`test_range_blockless_sort_by_enumerator` BUILDFAIL→**PASS**, byte-identical to
CRuby, with 0 PASS regressions and no new DIFF. The gate is green
(inventory 105/105, ledger agree=107 refuse=19 diverge=2). No shared code
changed (`src/codegen_crystal.c` only), so `make test` is not implicated.

Expected at HEAD: **PASS 1,385**, BUILDFAIL 320, REFUSED 7,347, DIFF 105.
Next item: the remaining concat element-type programs; the poly-hash store
model stays parked (`BLOCKERS.md`).
