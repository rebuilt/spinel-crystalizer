# `to_a`/`entries` never call a block

Date: 2026-11-01 (iteration 441).

## Question

`test/each_with_index_to_a_ignores_block.rb` is baselined DIFF:

```ruby
a = %w[x y]
calls = 0
p a.each_with_index.to_a { |n, i| calls += 1; n * 2 }
p a.each_with_index.entries { |n, i| calls += 1; 0 }
p [3, 4].each_with_index.to_a { |n, i| n + i }
p calls
```

CRuby answers the pairs and `calls == 0` -- `Array#to_a`/`Enumerable#entries`
take no block, and a block handed to them is never called.

## Measurement 1: what the emitter did

```sh
bin/spinel --target crystal test/each_with_index_to_a_ignores_block.rb -S
```

```
p((a.each_with_index().to_a.to_a() do |n__bp13, i__bp13| ... end))
```

The blockless `each_with_index` already materializes to
`a.each_with_index().to_a`, and the user's `.to_a { }` was then emitted as a
second `.to_a(&)`. Crystal's `to_a(&)` MAPS, so the block ran and the program
printed `["xx", "yy"]`, `[0, 0]`, `[3, 5]`, `4` (a DIFF).

## Measurement 2: the rule is general, not the chain

```sh
$ cat q.rb
a = [1, 2]; c = 0
p a.to_a { |x| c += 1; x * 10 }
p c
h = { "k" => 1 }
p h.to_a { |x| c += 1 }
p c
```

Emission: `p(a.to_a())` (block already dropped for an Array-typed receiver) but
`p((h.to_a() do |x| ... end))` for the Hash -- Crystal's `Hash#to_a(&)` maps,
where Ruby ignores the block. So the rule belongs to `to_a`/`entries`
themselves, not to the enumerator chain: Ruby's `to_a` accepts no block at all,
so the block is never called for ANY receiver and dropping it is exact.

## Implementation

`cr_emit_call`: `to_a`/`entries` with zero arguments and a block whose name is
not a user method emits the receiver alone. It subsumes the iteration-440
special case for the materialized `Range#sort_by` enumerator (that arm is
replaced, and the range test re-ran PASS) and the pre-existing arm that already
dropped the block for Array-typed receivers.

## Result

Manifest delta is exactly 1 program (`test_each_with_index_to_a_ignores_block`;
no other corpus program's emission moved -- only four top-level tests pass a
block to `to_a`/`entries`, and two of those refuse earlier). A 42-program
targeted run (those four plus the `each_with_index`/`with_index`/Range-walk
tests) gives exactly the intended transitions: the target DIFF→**PASS**, plus
iteration 440's `test_range_blockless_sort_by_enumerator` BUILDFAIL→PASS (still
un-adopted in the baseline), with 0 PASS regressions and 0 other moves. The
target is byte-identical to CRuby on all four lines, including `calls == 0`.
Gate green (inventory 105/105 -- the row stays until the next full run adopts
the transition -- ledger agree=107 refuse=19 diverge=2).

Expected at HEAD: **PASS 1,386**, DIFF **104** (13 fixable), BUILDFAIL 320,
REFUSED 7,347. Next item: the remaining concat element-type programs and the
other 13 fixable DIFF rows.
