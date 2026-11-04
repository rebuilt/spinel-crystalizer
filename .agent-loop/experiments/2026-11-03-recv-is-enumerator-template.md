# 2026-11-03 (37) — the `recv` block call belongs to the `builtins/enumerator.rb` TEMPLATE, not the user's call (measured; no source change)

The last two iterations tried to reach the block that binds an array-literal
element by walking the node table (literal → its `[]` caller → a `recv` local →
the block-bearing `each`). Today's probe found where `recv` comes from:

```
$ grep -n "def __enumw_map" builtins/enumerator.rb
13:def __enumw_map(recv)
15:  recv.each { |x| acc << yield(x) }
```

`recv` and `acc` are the parameters of the BUILTIN enumerator helpers, which are
parsed from `builtins/enumerator.rb` and spliced into every program that uses
them. The `each` call that carries a block and reads a local named `recv` is that
TEMPLATE's body — not the user's `[…].each_with_index { |x, i| … }`, whose own
call node names no block in the table (600's `blk=-1`). Every node-table route
was therefore walking the wrong call: the link between the user's literal and the
user's block exists only in the ANALYZER (which rewrote the call), never as a
node reference the emitter can follow.

## Conclusion (final for this rung)

The element-iterator binding must be recorded by the analyzer at the desugar site
(`desugar_builtin_enum_calls` / `desugar_enum_walk_calls`, where both the original
call and its block are in hand) and exposed as a node flag. That one flag plus a
per-call-site `Array(SpValue)`/`Array(T?)` conversion is the single piece behind
`value_leaves_logic`, `nested_while_shared_header` and
`hash_nil_key_local_copy`; no emitter-side walk can substitute for it.

No source change; the tree is at HEAD.

Counts unchanged: PASS 1,527 expected / DIFF 47 / BUILDFAIL 307 / REFUSED 7,276.
