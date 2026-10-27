# 2026-10-27 — map!/collect! writing back into a boxed array

Item: `test_map_bang_empty_receiver` (BUILDFAIL, `expected argument #2 to
'Array(SpValue)#unsafe_put' to be SpValue, not String`).

## Measurement

`a = []; a.map! { 0 }` — the empty literal pins `a` to `Array(SpValue)`, and
Crystal's `map!` stores the block's raw `Int64` back through `unsafe_put`, which
requires an `SpValue`. The block tail has nothing to widen against (the receiver
is empty), so the boxing step never ran.

## Change

`sp_map_bang_boxed(a : Array(SpValue)) { }` stores `sp_box(yield a[i])` back in
place and answers the array (Ruby's `map!` returns self). Emitted for `map!`/
`collect!` with a block when the receiver is a pinned boxed array
(`cr_recv_pin_kind == 1`), guarded by `uses_map_bang`.

## Result

- `test_map_bang_empty_receiver`: BUILDFAIL → PASS (all seven lines, including
  the mixed-literal `d.map! { |v| v.to_s }`).
- Manifest changed for exactly that one program. Gate green.
