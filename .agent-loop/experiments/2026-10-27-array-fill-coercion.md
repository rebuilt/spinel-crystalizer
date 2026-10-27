# 2026-10-27 — Array#fill with Ruby's start coercion

Item: the `Array(SpValue)#fill` value-boxing cluster (`test_array_fill_boxed_offsets`,
`test_array_fill_range_arity`; both BUILDFAIL).

## Measurement

```
[].fill("x", 0..2, 5)            # TypeError: no implicit conversion of Range into Integer
[].fill("x", "a".."b", 1)        # same
[1,2,3].fill(9, w(nil), w(2))    # [9, 9, 3]   (nil start is 0)
[1,2,3].fill(9, w(-2))           # [1, 9, 9]   (negative counts from the end)
[1,2,3].fill(9, 1, w(nil))       # [1, 9, 9]   (nil length fills to the end)
[1].fill(9, w("a"))              # TypeError: no implicit conversion of String into Integer
```

Crystal's `fill` takes Ints only and needs an `SpValue` for a pinned
`Array(SpValue)`; the emitted program failed on the first arm
(`Array(SpValue).new.fill("x", ...)`).

## Change

`sp_arr_fill(a, value[, start[, len]])` implements Ruby's coercion: a `nil`
start is 0, a negative start counts from the end, a `nil` length fills to the
end, a `Range` start WITH a length raises TypeError ("no implicit conversion of
Range into Integer"), and any other non-Int start raises with its Ruby class
name. The value is boxed when the receiver is `Array(SpValue)`
(`sp_fill_elem`). Emitted for `fill` when the receiver is a pinned boxed array or
the start/length is Nil/String/Range/poly — the plain `fill(9, 1)` forms keep
Crystal's native call.

## Result

- `test_array_fill_boxed_offsets`: BUILDFAIL → PASS.
- `test_array_fill_range_arity`: BUILDFAIL → PASS (the side-effect order is the
  native left-to-right argument order, so `receiver`/`value`/`range`/`length`
  print before the TypeError).
- Manifest changed for 5 programs, all re-run: 2 PASS, 3 BUILDFAIL unchanged
  (`array_fill_offset_check`, `issue_3223`, `nilable_int_slot_boxed_nil`).
- Gate green.
