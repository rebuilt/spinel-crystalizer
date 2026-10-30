# String#bytes and Array#insert on a literal (iteration 276)

## Part 1: `String#bytes` (measured, reverted)

Hypothesis: Crystal's `String#bytes` is `Array(UInt8)` where Ruby's is
`Array(Integer)`, so a typed accumulator (`keep << "row".bytes`) build-fails;
emitting `recv.bytes.map(&.to_i64)` would restore the Ruby element kind.

Measurement over all 149 corpus programs mentioning `.bytes`, after the
iteration-275 chr/call-receiver code:

```
only transition: test_io_nul_bytes REFUSED -> BUILDFAIL  (caused by 275's
                 call-receiver arm, not by the bytes projection)
```

No status moved. Reverted: a 149-program emission churn for no PASS. The
projection is still correct and is a candidate if a future rung needs the
element kind, but it is not a PASS rung by itself.

## Part 2: `Array#insert(i, v)` on a literal (landed)

`insert` is not when it reaches the generic name gate. The no-value form and the
boxed two-value form have arms; a plain literal receiver with a plain value
falls through to `method 'insert' is not in the Crystal subset`. Ruby's insert
pads with nil past the end (which a typed `Array(Int64)` cannot hold), which is
why the name is refused wholesale.

For a LITERAL receiver and a LITERAL index in range, Crystal's insert is exact.
Probed against CRuby for every negative index down to `-len-1` and for
`index == len`:

```
[1,2,3].insert(1,9)  -> [1, 9, 2, 3]     (both)
[1,2,3].insert(3,9)  -> [1, 2, 3, 9]     (both)
[1,2,3].insert(-1,9) -> [1, 2, 3, 9]     (both)
[1,2,3].insert(-4,9) -> [9, 1, 2, 3]     (both)
[1,2,3].insert(-2,9) -> [1, 2, 9, 3]     (both)
[1,2,3].insert(4,9)  -> Ruby pads nil; Crystal raises IndexError -> still refused
```

The arm requires a homogeneous literal array (no splat, one element kind) and a
value of that kind (or a poly array), so the store type-checks.

Measurement over all 106 corpus programs mentioning `.insert(`:

```
REFUSED -> PASS  test_array_insert_no_values
```

No other transition, no PASS lost. Manifest delta is exactly that program.
Expected at HEAD: **PASS 1,149**, DIFF 57, BUILDFAIL 318, REFUSED 6,413.
