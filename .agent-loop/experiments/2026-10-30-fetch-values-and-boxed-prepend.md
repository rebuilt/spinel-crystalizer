# Array#fetch_values (+ boxed empty-literal prepend) (iteration 277)

## Hypothesis

The two sole-obstacle `fetch_values` programs need Ruby's
`Array#fetch_values(*indexes) { |missing| }`: values at present indexes, the
block's answer (called afresh with the ORIGINAL index) for a missing one, and
`IndexError` when there is no block. Crystal has no such name.

## Probe / design

A boxed `Array(SpValue)` result lets the array's element kind and the block's
return kind differ, exactly as a Ruby Array does. Crystal overloads by block
presence (probed), so one helper pair suffices:

```crystal
def sp_arr_fetch_values(a : Array(T), idxs : Array(Int64)) : Array(SpValue)
def sp_arr_fetch_values(a : Array(T), idxs : Array(Int64), &block : Int64 -> U)
```

A negative index counts from the end; the block receives the original index;
the blockless missing index raises `IndexError`.

## Result

The arm emits `sp_arr_fetch_values(recv, [indexes])` (optionally with the
emitted block) for an Array receiver whose every index is `TY_INT`; the helper is
appended post-body only when used.

`test_array_fetch_values_block_literals` PASSES at once. `test_array_conformance_batch5`
then exposed a hidden build error at its first line: `[].prepend(2, 3)` emitted
`Array(SpValue).new.unshift(2_i64, 3_i64)` with raw arguments. The boxed-push
arm only recognized a pinned local/call receiver, not the empty literal whose
own spelling is the boxed carrier, and it did not know `prepend` (Ruby's
`unshift`). Extending it to an empty untyped literal and to `prepend` (emitted
as `.unshift`) made that line exact too.

Measurement over all 103 corpus programs mentioning `.fetch_values(`,
`.prepend(` or `.unshift(`:

```
REFUSED -> PASS  test_array_conformance_batch5
REFUSED -> PASS  test_array_fetch_values_block_literals
```

No other transition, no PASS lost. Manifest delta is exactly those two
programs. Expected at HEAD: **PASS 1,151**, DIFF 57, BUILDFAIL 318, REFUSED
6,411.
