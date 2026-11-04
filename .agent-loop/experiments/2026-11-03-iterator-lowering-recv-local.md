# 2026-11-03 (30) — the lowered iterator's source is a synthetic local `recv`, and its write does not resolve (measured; no source change)

Follow-up to 601. Walking one more hop from the block-bearing `each` call:

```
[DBG chain call=8 name=each r=9(LocalVariableReadNode) r2=-1(-)]
```

The receiver of the lowered `each` is a LOCAL READ named `recv` (the desugarer's
synthetic receiver slot), not a call and not the literal. A post-pass tried the
documented path from there — `cr_local_single_write_value(read)` -> the write's
value -> its receiver -> the array literal (directly, or through the `[]` element
read the lowering adds) — with the block's first parameter required to be
all-nil-safe in the tally (the widened-hash-key rule from 599). It compiled and
did not fire: `b` stayed `Int64` and `[3, b]` stayed `Array(Int64)`.

So the synthetic local's write is not reachable through
`cr_local_single_write_value` at this point (a synthetic write node, or a scope
the read is not recorded in), and the chain cannot be reconstructed from the node
table alone by that route.

## Next attempt (unchanged conclusion, one hop further)

Record the element-iterator binding in the ANALYZER's block lowering, where the
original call, the block and the receiver are all in hand, and expose it as a
node flag the emitter reads (the same place `enum_self_result` comes from). That
is the only route that does not depend on reconstructing the desugarer's synthetic
locals.

Reverted; the tree is at HEAD.

Counts unchanged: PASS 1,524 expected / DIFF 50 / BUILDFAIL 307 / REFUSED 7,276.
