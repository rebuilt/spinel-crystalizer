# A local with a BOXED and a DIRECT write of one class (measured, no source change)

Date: 2026-11-05 (iteration 727).

## Frontier item

`test_hash_one_class_value_unbox` (BUILDFAIL): `undefined method 'n' for SpValue`
at

```ruby
it = Item.new(-1)
it = h["k9"]     # a boxed hash value
p it.n
```

The local is emitted as `Item | SpValue`; its reads are emitted with the typed
`it.n()` because the analyzer types the local `Item`, and the existing
`spvalue_locals` registration (which unboxes such reads) requires a SINGLE write
(`wn == 1`).

## Measured

* Relaxing the registration to every write being either a BOXED read or a direct
  value of the local's class, plus a union-tolerant helper
  (`sp_unbox_as_or(v : SpValue, cls)` / `sp_unbox_as_or(v : T, cls)`), did NOT
  fire: the registration sits late in the `NK_LocalVariableWriteNode` arm and the
  second write (`it = h[...]`, a CallNode value) takes an earlier branch, so the
  pin is never added; the read therefore still emits `it.n()`.
* Moving the scan to the TOP of the write arm was not completed before the turn
  ended; the tree is at HEAD.

## Next attempt (recorded)

Scan the local's writes at the TOP of `NK_LocalVariableWriteNode` (before the
dup/SpStr/hash-first-binding branches, which return early), register in a set
read by a union-tolerant unbox (`sp_unbox_as_or`), and verify the emitted type
is `SpValue | T` (the first write being the direct value). The helper must be
emitted conditionally (flag-gated) so no other program's prelude moves.

Gate: green at HEAD with no source change.
