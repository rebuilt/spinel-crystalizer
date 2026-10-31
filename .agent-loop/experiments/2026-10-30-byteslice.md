# `String#byteslice` (iteration 319) -- validated, not landed

## Hypothesis

The `byteslice` bucket (3 sole-obstacle programs) maps to Crystal's
`byte_slice?`: Ruby answers nil out of range and nil for a NEGATIVE length, and
Crystal's `byte_slice?` matches every probed case (byte offsets, negative start,
clamping a long count, the range form) except the negative count, which raises
`ArgumentError`.

## Probe

```
Crystal byte_slice?(1, 2)  -> "é"   Ruby byteslice(1, 2) -> "é"
byte_slice?(1, 99)         -> "élo"  byteslice(1, 99)    -> "éllo"  (clamped)
byte_slice?(99, 1)         -> nil    byteslice(99, 1)    -> nil
byte_slice?(1..2) / (1...2) / (3..) / (99..) all agree
byte_slice?(0, -1)         -> ArgumentError   Ruby: nil
```

A `sp_byteslice` helper (nil for a negative length, else `byte_slice?`) closes
that one gap, with the same overloads as the Array helper.

## Result

The only program it changes is `test_slice_length_overflow`, and the change is
REFUSED→DIFF for an unrelated reason: the program starts with
`n = ARGV[0].to_i`, which CRuby reads as `nil.to_i == 0` and Crystal reads as an
`ARGV[0]` IndexError — a pre-existing ARGV model gap, not the helper. No PASS,
so the arm is reverted.

## State

No source change; the tree is byte-identical to `b1681c3b2` and the counts hold
at **PASS 1,218**, DIFF 64, BUILDFAIL 350, REFUSED 6,305.
