# A blockless `map`/`collect` as `Enumerator.new(recv)` — built, measured, REVERTED (2026-12-05, n286 probe)

## Hypothesis

`cr_blockless_enum_sel` already recognised Ruby's blockless
`select`/`reject`/`find_all`/`filter` Enumerator (spelled as Crystal's
blockless `each` iterator), and the `map` arm of `cr_emit_call_special` still
named a REFUSAL for a blockless `map` on an Array ("Crystal's Array#map
requires a block and the backend's Enumerator is eager"). The interrupted tree
carried a candidate rung that

1. lifts the `map`/`collect` refusal and spells the value `Enumerator.new(recv)`
   (the runtime's materialized wrapper) rather than the `each` iterator,
   "because Ruby's Enumerator answers `to_a`/`entries` with the RECEIVER's
   elements whatever block it is handed";
2. adds `cr_enum_src_trace` (follow the analyzer's synthetic `__enum_src_N`
   temp to its one write), `cr_read_is_array_container` (an index read of a
   hash literal whose values are all arrays IS a Crystal Array), and
   `cr_enum_recv_kind` on top of them, so a STORED blockless value is
   recognised where it used to be typed UNKNOWN;
3. peels `ParenthesesNode` wrappers in `cr_blockless_enum_sel`, so
   `p a.map.to_a { }`-style chains reach the recogniser.

## Measurement

The fresh emission manifest differs from `HEAD` in exactly four rows, all
previously refused:

```
test_blockless_enum_to_a_ignores_block   REFUSED -> BUILDFAIL
test_enum_with_index_map                 REFUSED -> BUILDFAIL
test_enumerator_each_blockless_self      REFUSED -> BUILDFAIL
test_poly_blockless_map_enum             BUILDFAIL -> BUILDFAIL (moved seam)
```

A 4-program corpus run (`/tmp/n286`) reports `BUILDFAIL 4`: **zero PASS**, so
the rung is a pure exposure. Each program's next seam:

```
test_blockless_enum_to_a_ignores_block  undefined method 'sum' for Enumerator(Int64)
test_enumerator_each_blockless_self     'Enumerator(Int64)#each' is expected to be invoked with a block
test_enum_with_index_map                undefined method 'with_index' for Enumerator(Int64)
test_poly_blockless_map_enum            undefined method 'each' for String (Array(Int64) | String)
```

The first three are missing members of the runtime `class Enumerator(T)`. So I
hand-patched the emitted `.cr` files with the two obvious additions
(`def each : self; self; end` and a `sum`), then built and diffed against the
oracle:

```
--- test_enumerator_each_blockless_self
< 1
< 2
< [3, 6]
> #<Iterator::Stop:0x...>
> #<Iterator::Stop:0x...>
> []
--- test_blockless_enum_to_a_ignores_block
< [10, 20]            (x11, and ["b","a"] twice, and [1,2,3] twice)
> #<Enumerator(Int64):0x... @items=[10, 20], @i=0>
> #<Indexable::ItemIterator(...) @array=[10, 20], @index=0>
...
< 30
> 40
```

## Conclusion — REVERTED, no source change

Completing this rung is not two runtime methods. The three programs need the
full **Enumerator VALUE model**:

- `#to_a`/`#entries` on an Enumerator must IGNORE a block Ruby never calls and
  answer the source elements — the emitted value is still Crystal's `each`
  iterator in the `select` family, whose `to_a { }` MAPS;
- `#class`/`inspect` must render Ruby's `#<Enumerator: [10, 20]:map>` label, not
  Crystal's `@items=`/`Indexable::ItemIterator` text;
- `#with_index` must be defined and answer the collected Array for a `map`
  enumerator and the SOURCE for an `each` one;
- `#each.each` must answer self (Crystal's iterator chain answers
  `Iterator::Stop`), and `#next` past the end must raise `StopIteration`.

And it already DIVERGES on the cheapest hand-patch (`sum` answered 40 where the
oracle prints 30, because the double-`each` chain re-incremented), so a partial
landing would ship a wrong answer rather than a refusal. That is the parked
`enumerator-value` family (already 2 rows in the DIFF inventory, families
`enumerator-value`), not a two-method rung.

The `__enum_src_N` trace and `cr_read_is_array_container` helpers are sound
individually and would be reusable by that model; they are dropped here because
nothing in the four programs gets past the runtime seam without it, and an
emitter change whose only effect is REFUSED->BUILDFAIL is debt.

## What the next attempt should do

Build the value first, as a GATED runtime class (`uses_enum_value`) rather than
an edit to the unconditional `CR_RUNTIME` `class Enumerator(T)` — that block is
emitted into every program, so touching it re-emits all 9,159. Then the
recognition above can land on top with the four programs as its acceptance set.
