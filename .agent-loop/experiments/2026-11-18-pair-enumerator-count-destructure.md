# Pair-Enumerator `count` block destructure (iteration 40)

## Item

`test/struct_member_arg_rooted` was one of the one-error BUILDFAIL singletons in
`.agent-loop/corpus/20261118-025750`:

```
2128 | d.name() != "n#{i__bp116}"
Error: undefined method 'name' for Int64 (compile-time type is (Int64 | Pair))
```

The source is

```ruby
p pairs.each_with_index.count { |d, i| d.name != "n#{i}" }
```

## Hypothesis

The runtime pair Enumerator materializes `[element, index]` Arrays. Crystal
infers `Array(Array(Pair | Int64))`, so the block's plain destructure
(`d, i = __cr_elem`) hands every parameter the union of the two positions and
`d.name` cannot resolve on the `Int64` arm. The pair's positions are statically
known (`element`, then the Integer index), so a per-position checked read
should restore both types.

## Experiment

Hand-patched the emitted `.cr` first:

```
d = __cr_elem4[0].as(Pair)
i__bp116 = __cr_elem4[1].as(Int64)
```

`crystal build --release` succeeded and the program was byte-identical to CRuby
(`0`, `0`, `0`). A first emitter attempt keyed the element type on the block
PARAMETER's analyzer type; it never fired because the analyzer types the
destructured parameter `TY_POLY`. Keying it on the blockless
`each_with_index` receiver's element kind works for a typed array, and for a
`TY_POLY_ARRAY` local built by pushes the same push scan that spelled its
declaration (`Array(Pair)`) answers the element kind
(`cr_find_pushed_elem`). One trap: reusing the `Buf` between the two
`cr_array_elem_type` attempts appended `Pair` to a failed `Object`, emitting
`ObjectPair`; the buffer is cleared before the retry.

## Landed

In `cr_emit_block`'s splat destructure, when the block is a two-parameter
`count` block whose receiver is the blockless `each_with_index` call
(`recv_ty == TY_ENUMERATOR`), the two parameters bind from position 0/1 with a
checked cast instead of the union destructure. Gated to an element kind the
source array (or its push scan) proves; otherwise the old destructure stays.

- `test/struct_member_arg_rooted` BUILDFAIL -> **PASS**, byte-identical.
- Manifest delta is exactly that one program.

## Rejected this turn

- `test/hash_chunk_pair_params` (`kv[1_i64].even?`): a Crystal Tuple's
  Int64-literal index returns the element union; only an Int32-literal index is
  exact (`kv[1]`). Fixing it needs a pair-tuple local set plus a literal-index
  emission change -- parked.
- `test/boxed_dir_io_names`: needs a mixed-literal cast for `Dir.open`/`File.open`
  PLUS `Dir#tell`/`#pos`/`#fileno` helpers (Crystal's Dir has neither) PLUS the
  File zero-argument `read` arm on a folded IO local. Multi-piece, parked.
- The broad `dup`-of-a-poly-parameter change (drop the SpStr rewrite when the
  receiver is an unconstrained poly parameter) turned
  `test/dup_untyped_index_write_shape` BUILDFAIL -> REFUSED: the copied local's
  index store is then a call on a polymorphic parameter. No gain; reverted.
