# Array#rotate! / #reverse! are native (iteration 294)

## Hypothesis

The fresh sole-obstacle survey (1,905 programs) lists `rotate!` and `reverse!`
as refused *names*. Crystal's `Array#rotate!` and `Array#reverse!` are in-place
mutators answering the receiver, exactly like Ruby's, so the refusal is only a
missing arm.

## Probe

The whole test-shaped battery matches Crystal 1.21 byte for byte:

```
a=[1,2,3,4,5]; a.rotate!(2) -> [4,5,1,2,3]
a.rotate!(-1)               -> [3,4,5,1,2]
a.rotate!(5), a.rotate!(7)  -> the modulo rotations
[] .rotate!  / [9].rotate!  -> the empty and single-element edges
[1.5,2.5,3.5].rotate!(1), ["a","b"].rotate!(-1)
p(f.reverse!) answers the receiver, as Ruby's does
```

## Change

An arm claims `rotate!` / `reverse!` on an Array (including an object array and
a widened `Array(SpValue)` carrier) and emits the native call; a user method of
the name keeps its own path, and a String `reverse!` (the mutable-string model)
is untouched.

## Result

Measured over the 4 programs whose emission changed:

```
REFUSED -> PASS         test_array_rotate_bang_kinds
REFUSED -> PASS         test_bundle_array_b
REFUSED -> PASS         test_int_array_rotate_window
REFUSED -> BUILDFAIL    test_local_rebind_after_self_returning_mutator
```

The last one advances to an unrelated gap (`sp_store_any` given an
`Array(Int64)`). No PASS lost; the manifest delta is exactly those four and the
full gate is green. Expected at HEAD: **PASS 1,195**, DIFF 56, BUILDFAIL 328,
REFUSED 6,358.
