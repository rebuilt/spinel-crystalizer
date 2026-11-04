# 2026-11-03 (28) — the array-literal element flow: the call's `block` ref is absent for this shape (measured; no source change)

## The row

`test_hash_nil_key_local_copy`:

```ruby
b = [5, 6][ARGV.size + 7]        # nil
seen = {}
[3, b].each_with_index { |x, i| seen[x] = i }   # a nil KEY is legal
p seen                            # {3 => 0, nil => 1}
h = seen
...
```

`b` is declared `Int64`, so the first line keeps the raising read. Its only read
is the ELEMENT of the array literal `[3, b]`, which the nil-use tally counts
unsafe. The chain that would make it safe is: element read → the literal is the
receiver of an ELEMENT ITERATOR → the block binds it to `x` → `x` is used as the
KEY of a widened-hash `[]=` (the rule landed in iteration 599 marks that read
safe).

## What was measured

A post-pass (`cr_mark_iterator_element_reads`) walked every `NK_ArrayNode`, found
the literal whose parent is a `CallNode` with `receiver == id` (verified: node
2122's parent is CallNode 2121 and its receiver IS 2122), and then asked the call
node for its block:

```
[DBG bail blk id=2122 blk=-1 k=-1]
```

`nt_ref(call, "block")` is **-1** for this call even though the emitted program
DOES carry the block (`[3_i64, b].each_with_index() do |x__bp19, __spwi0|`). The
descriptor the emitter used for the emission is not reachable from the parent map
this pre-pass walks — the analyzer's block lowering gives the emitted call a block
the original call node does not name, so a pre-pass keyed on the CALL node cannot
see it.

The tally for `b` before the attempt: `[DBG recs b: 2136:s0]` (one read, unsafe).

## Next attempt

Find the block through the SAME path the emission uses (the desugared call or the
block scope's `Scope.block_node`), not through `nt_ref(call, "block")` on the
original node; or record the element-iterator binding during the ANALYZER's block
lowering, where both the call and the block are in hand. Then re-run the two
`hash_nil_key_*` rows and `test_or_default_never_nil`, and require 0 PASS
regressions.

Reverted; the tree is at HEAD.

Counts unchanged: PASS 1,524 expected / DIFF 50 / BUILDFAIL 307 / REFUSED 7,276.
