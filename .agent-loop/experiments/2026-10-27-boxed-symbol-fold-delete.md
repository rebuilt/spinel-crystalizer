# 2026-10-27 — boxed symbol folds, Array#delete with a block, statement `flatten!`

Item: `test_array_fold_delete_flatten_rindex` (BUILDFAIL, `expected argument #1
to 'Int64#+' to be ... not SpValue` at `[].reduce(10, :+)`).

## Rejected first: the blockless-Enumerator arm

`test_poly_blockless_map_enum` was the queued item. An `SpEnum` object (replay
`map`/`select`/`reject`/`to_enum` on `each`, `to_a`, Ruby's inspect) was
prototyped and reverted: the program then fails on `a.each` where
`a = cond ? [3, 1] : "s"` emits `Array(Int64) | String`. That is union-receiver
dispatch, not the enumerator — a separate (parked) rung. Measured and dropped
rather than landed with nothing to show.

## What landed

1. **A literal `reduce(:op)` over a BOXED array**: the native fold does
   `Int64 + SpValue`, which does not compile. The runtime already has the
   operator dispatch (`sp_reduce_sym` with and without a seed); it is now used
   for `inject(init, :op)` on a pinned `Array(SpValue)` and for a `:op` fold over
   a Range (`(1...1).reduce(:+)` is nil, `sp_reduce_sym` answers nil for an empty
   input). The gate is deliberately narrow: without it, four PASSing programs
   (`hash_values_inject_sym`, `issue_2951`, `issue_3238`,
   `reduce_symbol_only_method`) changed result types or rendering, because the
   helper answers a boxed value where the native fold answered a concrete one.
2. **`Array#delete(obj) { block }`**: Crystal's `delete` takes no block. Ruby
   deletes EVERY equal element and answers the last one, or the block's value;
   `sp_arr_delete` implements that.
3. **Statement-position `flatten!` on a local**: Crystal has only `flatten`, so
   the statement is emitted as `(a = a.flatten)`. The value position keeps the
   raw call (Ruby's nil return when nothing changed is observable there).

## Result

- `test_array_fold_delete_flatten_rindex`: BUILDFAIL → PASS.
- `test_str_array_delete_boxed_needle`: BUILDFAIL → PASS (the delete helper).
- Manifest changed for 3 programs (`issue_3181` re-ran PASS); the wider sweep on
  the 8 programs the first cut touched showed 7 PASS and no PASS regression.
- Gate green.
