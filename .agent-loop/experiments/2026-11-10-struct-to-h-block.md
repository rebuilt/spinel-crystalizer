# Struct#to_h with a block

Date 2026-11-10 (iteration 870). Frontier: STATE iteration 869's list, item (3)
of the BUILDFAIL survey tail (`'P#to_h' is not expected to be invoked with a
block, but a block was given`, two corpus programs).

## Hypothesis

The emitter already synthesizes `def to_h` (the `{ :x => @x }` form) for every
pure Struct, so the NO-BLOCK call works; the block form is emitted as
`<recv>.to_h() do |k, v| ... end`, which Crystal rejects because its generated
method takes no block. Ruby's block form pairs each member symbol with its value
and builds a Hash from the `[k, v]` Array the block answers.

## Probes

1. `pairs = [{:x, 1}, {:y, 2}]; pairs.to_h { |e| ... }` — Crystal's
   `Enumerable#to_h(&)` requires the block to answer a `{K, V}` Tuple; an
   `Array` answer does not type check.
2. Crystal has NO `(a; b)` sequence syntax (`unterminated parenthesized
   expression`), but `begin; a; b; end` works as a value.
3. `pairs.to_h { |__e| begin; k, v = __e; {k.to_s, v * 2}; end }` builds
   `Hash(String, Int64)`; the Tuple destructure binds `k, v` from the pair.
4. Crystal's `Hash#inspect` already renders Ruby 4.0's form for symbol keys
   (`{x: 1}`), so the existing `p` helper needed no change.

## Change

In `cr_emit_call_special`, before the Array `#to_h` arms: a `to_h` with a block
on a Struct receiver (not Data, not a user-defined `to_h`) whose block is a
two-parameter form whose tail is a two-element array literal emits

```
(begin; __spthN = <recv>; [{:x, __spthN.x}, ...].to_h { | __spthpN |
  begin; <k>, <v> = __spthpN; {<e0>, <e1>}; end }; end)
```

The receiver is evaluated once, the member values come from the emitted readers,
and any other block shape (a non-array answer, a rest parameter, a Data, a
member without a reader) is a NAMED refusal.

## Result

`test_struct_to_h_block` and `test_struct_to_h_block_key` BUILDFAIL→**PASS**,
byte-identical to CRuby. Manifest delta is exactly those two programs. Expected
next adoption: PASS 1,788, BUILDFAIL 182, REFUSED 7,155.
