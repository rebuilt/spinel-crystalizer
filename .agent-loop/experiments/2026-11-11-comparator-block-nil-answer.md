# A comparator block that answers nil raises Ruby's ArgumentError (iteration 919)

Item: `test/sort_block_nil_answer.rb` (BUILDFAIL at the 918 HEAD).

## Hypothesis

The build error is `sp_min_cmp([0, 1, 2, 3]) do |a, b|` "expected block to
return Int32, not (Int32 | Nil)": `Float#<=>` is nilable, so a block that folds
its answer (`by_key`) types as `Int32?`. Ruby raises
`ArgumentError: comparison of A with b failed` when a comparator answers nil.

Measurement also showed the `sort` half has no build error (Crystal's own
`Array#sort` accepts a nilable comparator block) but raises Crystal's own text:
`Comparison of 2 and 1 failed` — capital C, "and", the operand VALUES on both
sides. The program's rescue prints the message, and its `sub` only normalizes
Ruby's `comparison of .+ with .+ failed`, so the message must be Ruby's.

## Commands / results (in /tmp/exp/sort-nil)

- `crystal build` of the emitted program: the error above at line 1761, first
  seam = `sp_min_cmp` (the `sort` lines above it compile).
- Probe `p1.cr`: `[0,1,2,3].sort { |x,y| x == 2 ? nil : x <=> y }` BUILDS and
  raises `ArgumentError: Comparison of 2 and 1 failed` (Crystal's text).
- Probe `p2/p6.cr`: a helper with `&block : (T, T) -> Int32?` accepts a block
  that statically answers Int32; inside it the block must be called
  (`block.call`, not `yield` — "can't use yield inside a proc literal"), and a
  `NoReturn` failure helper (`sp_cmp_fail`) narrows `r` both through
  `return sp_cmp_fail(x, m) if r.nil?` (min fold) and through the ternary
  `r.nil? ? sp_cmp_fail(x, y) : r` (sort comparator).
- Probe `p5.cr`: a `break` inside the caller's block is a COMPILE error once the
  block is captured (`&block`), so the sort arm must skip a block containing a
  break (the same guard the other captured-block arms use).
- CRuby 4.0.9 (`/tmp/exp/sort-nil/raw.rb`): the text is
  `comparison of <left class> with <right value-or-class> failed` — exactly the
  render `sp_cmp_user` already implements; measured rows
  `Integer with 2`, `Float with 2.5`, `Symbol with :b`, `Array with Array`.

## Conclusion

One rung, five pieces:

1. a gated `sp_cmp_fail(x, y) : NoReturn` in the `uses_cmp_any` prelude with the
   `sp_cmp_user` render (and `sp_cmp_user`'s generic body delegates to it);
2. `sp_min_cmp`/`sp_max_cmp` take `&block : (T, T) -> Int32?` and fold a nil
   answer into `sp_cmp_fail(x, m)` (Ruby's pair: the yielded element left, the
   accumulator right — measured: `min nil` names `Integer with 3` for
   `[3,1,2].min { |a,b| a == 1 ? nil : a <=> b }`);
3. new gated `sp_sort_cmp`/`sp_sort_bang_cmp` helpers with the same fold, so the
   sort's message is Ruby's;
4. an emitter arm claiming `sort`/`sort!` with a comparator block on an ARRAY
   receiver (skipping a block with a `break`), setting `uses_sort_cmp` and
   `uses_cmp_any`;
5. the min/max comparator arm sets `uses_cmp_any` too (it now needs
   `sp_cmp_fail`).
