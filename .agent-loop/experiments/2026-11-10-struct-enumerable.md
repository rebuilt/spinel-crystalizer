# Struct's Enumerable surface (`each`, blockless `each`, `each_with_index`)

Date: 2026-11-10 (iteration 882)

## Item (from STATE `## NEXT`)

Struct's remaining Enumerable surface: `each_with_index` and a blockless `each`
on a Struct instance, which the synthesized-method emitter does not provide
(iteration 871 added the block `each`/`each_pair` only).

## Hypotheses and the cheapest discriminating programs

Worked in `/tmp/exp/struct-enum/`.

Probe `c.rb`:

```ruby
Point = Struct.new(:x, :y)
pt = Point.new(1, 2)
pt.each { |v| print v, " " }; puts
pt.each_with_index { |v, i| print i, ":", v, " " }; puts
```

`bin/spinel --target crystal c.rb -S` emitted
`pt.each_with_index() do |v, __spwi1| ... end` (the analyzer resolves it —
`synth_struct_each` in `analyze.c` creates `each`/`each_pair`/`each_with_index`
scopes whose def_node carries `synth: "struct"`), and `crystal build` failed:

```
Error: undefined method 'each_with_index' for Point
```

so the analyzer has the method but the emitted class does not: `cr_emit_class`
walks the class body's AST nodes, and those synthesized defs live only in the
scope table. Same for the blockless `each`: `p pr.each.to_a` was refused at the
emitter ("a compiler-synthesized helper call (`__enum_to_a`)") because the
analyzer routes a blockless reader through the synthesized `__enum_to_a` body
(`acc = []; each { |v| acc << v }; acc`), which `cr_emit_method` deliberately
never emits (`__`-prefixed).

Measured reach (all 451 `test/*.rb` files that mention `Struct.new`, emitted and
checked for the two helpers): 9 programs reach `__enum_to_a`, 4 `__to_enum_each`;
only ONE of them (`test_struct_each_with_index_blockless`) has a single obstacle.
No corpus program reaches a *block form* `each_with_index` on a struct at all
(the only file naming it, `test_struct_member_iterator_names`, has a MEMBER of
that name, which its accessor answers).

## The shape that fixes the most: `include Enumerable`

Hand-patched the emitted `test_poly_each_struct_reaches.cr` (a BUILDFAIL:
`undefined method 'each' for Point (compile-time type is (Array(Int64) | Point))`)
with

```crystal
class Point
  include Enumerable(Int64)
  ...
  def each(&)
    yield @x; yield @y; self
  end
end
```

and the program became byte-identical to CRuby: with `each` present, Crystal
resolves `m.each` and `m.map { }` on the `Array | Point` union itself.

Probes that sized the rest:

- `include Enumerable(Int64 | String)` over heterogeneous members works;
  `each(&)` + a no-block `def each : Enumerator(T)` overload coexist (Crystal
  overloads on block presence), so the blockless form answers the runtime
  `Enumerator(T)` (`next`/`peek`/`rewind`/`map`/`select` all present).
- `def each_with_index : Enumerator(Tuple(T, Int32))` gives Ruby's blockless
  `[value, index]` pairs (a Tuple renders as an Array through the existing
  Tuple shim and auto-splats in `|x, i|`); the block form still goes to
  Enumerable's and answers the struct, as Ruby does.
- `Enumerable` answers `includes?`, not Ruby's `include?`, and has no
  no-block `sort`; both stay whatever they were (the emitter has its own arms).
- `Enumerable#each_with_index` needs a block, which is why the no-block overload
  is emitted.

## What was landed

`src/codegen_crystal.c`:

1. `cr_struct_enum_member_conflict()` — a member named after any Enumerable
   method keeps the struct's pre-Enumerable shape (Ruby's accessor wins over the
   module's method; `test_struct_member_iterator_names` is the canary).
2. `cr_struct_elem_types()` — the member types in declaration order, deduped, as
   one union (a mutable-String member keeps `String | SpStr`).
3. `cr_emit_class`'s pure-Struct block emits `include Enumerable(<union>)`,
   `def each(&)` (yields the members, answers self), `def each : Enumerator(<union>)`
   and `def each_with_index : Enumerator(Tuple(<union>, Int32))`, gated off a
   struct ANCESTOR (it already inherits the module and its `each`) and off a
   program-defined `each`/`each_with_index`.
4. The synthesized `__enum_to_a` call is answered as `(recv).to_a` when the
   receiver is such a Struct (`to_a` is exactly the member list the synthesized
   body builds), refused when the value only reaches `next`/`peek`/`rewind`
   (a materialized Array has none).

## Measured result

Targeted run over all 451 `Struct.new` programs (`scripts/crystal_corpus.sh`):

```
test_poly_each_struct_reaches:          BUILDFAIL -> PASS
test_struct_each_with_index_blockless:  REFUSED  -> BUILDFAIL
changed: 4 of 451   (the other two are non-corpus test_ files)
0 PASS regressions
```

`test_struct_each_with_index_blockless`'s next seam is a PRE-EXISTING gap, not
this rung's: it stores a blockless pair enumerator (`e = pr.each_with_index`)
and calls `e.next`. The analyzer materializes the stored chain with an inserted
`.to_a`, so the value is an Array; `[1, 2].each_with_index` fails the same way
(probed: `f = [1, 2].each_with_index; p f.next` emits
`f = [1, 2].each_with_index().to_a` and Crystal answers
`undefined method 'next' for Array(Tuple(Int64, Int32))`). That is the next
candidate item: the stored blockless pair chain needs the runtime `Enumerator`
(the `g->cur_ctx.value && !chain_recv` arm in `cr_emit_with_index_chain` never
fires because the inserted `to_a` makes it a chain).

Manifest delta: exactly the 50 emitted programs that define a `Struct.new`, all
reviewed (0 non-Struct programs changed).
