# 2026-11-03 (29) — the iterator lowering hides the literal: the block-bearing call is `each` over a synthetic `recv` (measured; no source change)

Follow-up to iteration 600's `[DBG bail blk … blk=-1]`. This turn asked where the
block really is, by listing every CallNode that carries a block together with its
receiver:

```
[DBG iter call=8  name=each recv=9  rk=CallNode rname=recv lit=9  lk=CallNode]
[DBG iter call=28 name=each recv=29 rk=CallNode rname=recv lit=29 lk=CallNode]
```

The analyzer's iterator lowering replaces `[...].each_with_index { |x, i| … }`
with a block-bearing **`each`** call whose receiver is a SYNTHETIC call named
`recv` — not the array literal, and not the `[]` call the parent map shows for
the literal (node 2122's only caller is 2121, an `[]` call with `blk=-1`).

So neither the parent map (the literal's parent) nor the block-bearing call's
receiver reaches both ends of the chain in one hop: the literal → `[]` → `recv`
→ `each { }`. A pre-pass has to walk that synthesized shape, and the shape is an
artifact of the lowering rather than a property of the source — which is why the
attempted post-pass (`cr_mark_iterator_element_reads`, keyed on
`nt_ref(call, "block")` over the literal's parent) never fired.

## Next attempt

Two options, both measured as the missing link here:

1. Walk the synthesized chain (`literal -> [] -> recv -> each{ }`) in the
   post-pass. The `recv` call is the emitter's own reconstruction, so the
   argument positions are stable, but the walk is keyed on an internal shape.
2. Record the element-iterator binding in the ANALYZER's block lowering, where
   the original call, the block and the receiver are all in hand, and expose it
   as a node flag (`enum_elem_block`) the emitter can read — the same place
   `enum_self_result` already comes from.

Option 2 is the durable one: the next rung that needs "what block does this
literal feed" (`value_leaves_logic`'s block-parameter widening too) needs exactly
that fact.

Reverted; the tree is at HEAD.

Counts unchanged: PASS 1,524 expected / DIFF 50 / BUILDFAIL 307 / REFUSED 7,276.
