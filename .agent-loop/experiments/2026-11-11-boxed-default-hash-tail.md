# A default-proc Hash in the boxed carrier: box the block's answer and read it back

Item: `test/ivar_recv_before_boxed_index_hash_block` (BUILDFAIL sibling of
iteration 925).

## Hypothesis

`@lut = [Hash.new { |h, k| @data = [0, 0, 0]; 1 }, 0][0]` lifts the mixed
literal into the boxed carrier, so the emitter spells

```crystal
@lut = sp_box([(Hash(SpValue, SpValue).new do |h, k|
  @data = [0, 0, 0]
  1_i64
end), 0_i64][0])
```

and Crystal rejects the builder: `expected block to return SpValue, not Int64`.
Boxing the block's TAIL (`sp_box((begin … end))`) should make it build.

## Experiment

`bin/spinel --target crystal prog.rb -S`, then `crystal build`.

1. Tail boxing alone: it BUILDS, but the program diverges:

   ```
   ref: 20 / [0, 0, 0]
   got: 10 / [10, 20, 30]
   ```

2. Probing the read path showed the box: `p @lut` is `SpValue` holding
   `SpBox(Hash(SpValue, SpValue))`. `@lut[:x]` reaches `SpValue#[]` →
   `SpBox#[]`, whose Hash arm was `v[i]?`.

   * Crystal's `Hash#[]?` with a non-matching key type answers nil and does NOT
     run the default block (probed: `Hash(String, Int64).new { 42_i64 }["a"]?`
     is nil, `["a"]` is 42).
   * The boxed carrier keys its entries with `SpValue`, so the raw Symbol key
     never matches anyway.

   So the default block never ran and the read answered nil (index 0).

## Fix

Two pieces:

1. the `Hash.new { }` arm in `cr_emit_call` sets `g->box_block_tail` when it
   chooses the boxed `Hash(SpValue, SpValue)` carrier, and `cr_emit_block`
   wraps that one body as `sp_box((begin … end))`;
2. `SpBox#[]`'s Hash arm for `Hash(SpValue, SpValue)` boxes the key and calls
   `v[k]` (catching `KeyError` to keep Ruby's nil for a default-less hash), so
   Crystal's stored default block runs exactly where Ruby's `Hash#[]` does.

Byte-identical to CRuby afterwards. The 63-program `Hash.new {` subset re-ran:
7 PASS, 7 BUILDFAIL, 49 REFUSED — the only transition is the target
BUILDFAIL→PASS.
