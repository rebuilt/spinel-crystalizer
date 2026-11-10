# Struct's own iterators: `each` and `each_pair`

Date 2026-11-10 (iteration 871). Frontier: the BUILDFAIL survey singleton
`undefined method 'each_pair' for Pt` (`test_struct_member_iterator_names`).

## Hypothesis

Ruby's Struct includes Enumerable: `each` yields each member VALUE, `each_pair`
yields each (member symbol, value) pair. The generated Crystal struct has
neither, so any block form is a build error. `to_h` (iteration 870) gave the
first half of the same family.

## Probes

1. `def each(&) yield @a; yield @b; self end` plus `def each` in the same struct:
   the block and blockless overloads coexist (Crystal's own `Array#each` shape).
2. A one-parameter block over a TUPLE yield auto-splats; over an ARRAY yield it
   does not (`f { |k, v| }` with `yield [:a, 1]` is a build error). So the pair
   shape must follow the block's arity: two parameters get `{:sym, value}`
   Tuples, one parameter the `[:sym, value]` Array Ruby yields.
3. Hand-patching the emitted `.cr` (each on `Plain`, each_pair on `Pt`) makes the
   program byte-identical to CRuby, so the iterators are the only obstacle.
4. The analyzer registers SCOPES for the Struct methods it synthesizes, so
   `cr_class_defines_method` cannot tell a user's `each` from the builtin one;
   `scope_is_struct_synth` (already exported by analyze.h) is the discriminator.

## Change

A call arm for `each`/`each_pair` on a Struct receiver that has no member of that
name and no own definition (new `cr_class_own_defines`):

- `each` with a block: `(begin; t = <recv>; t.to_a.each <block>; t; end)`.
- `each_pair` with a two-parameter block: `[{:a, t.a}, …].each <block>`.
- `each_pair` with a one-parameter block or no block: `[[:a, t.a], …].each …`.
- a blockless `each` (Ruby's Enumerator) and a block that can `break` are named
  refusals.

## Result

`test_struct_member_iterator_names` BUILDFAIL→**PASS**, byte-identical to CRuby
(12 lines: the member-named accessors on `Row`, `Pt#each_pair { |k, v| }`,
`Plain#each` and `Plain#each_pair.to_a`). Manifest delta is exactly that
program; the 41 baselined PASSes that mention `Struct.new` all hold. Expected
next adoption: PASS 1,789, BUILDFAIL 181, REFUSED 7,155.
