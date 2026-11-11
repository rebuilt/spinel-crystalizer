# Iteration 900 — `Array#fill` with a non-Integer offset

Item: `test_array_fill_offset_check` (baseline BUILDFAIL).
First build error: `expected argument #2 to 'Array(String)#fill' to be Int or
Range(B, E), not Symbol` on `["a"].fill("z", :s)`.

## Measurement

`Array#fill(value, start[, length])` already had a gated helper family
(`sp_arr_fill` / `sp_arr_fill_start`, emitted on `uses_arr_fill`) carrying
Ruby's coercion: nil start = 0, a String/Symbol start raises
`TypeError: no implicit conversion of X into Integer`. The routing gate
(`odd_fill`, `cr_emit_call_special`) listed only nil/String/Strbuf/poly/Range/
Float-range offsets, so a SYMBOL or FLOAT offset fell through to Crystal's own
`fill`, which rejects it at compile time.

Hand-patch of the emitted `.cr` (the last line rewritten to
`sp_arr_fill(["a"], "z", :s)`) built and matched the pinned `.expected` byte for
byte, so the pieces were known to be sufficient before touching the emitter.

## CRuby probe (oracle: `ruby` 4.0.9 in this checkout)

```
[1,2].fill(0,nil)        -> [0, 0]
[1,2].fill(0,nil,1)      -> [0, 2]
[1,2].fill(0,nil,nil)    -> [0, 0]
[1,2,3,4].fill(0,2.9)    -> [1, 2, 0, 0]        (a Float start truncates)
[1,2].fill(0,1.0,1.0)    -> [1, 0]
[1,2].fill(0,Float::INFINITY)  -> RangeError "float Inf out of range of integer"
[1,2].fill(0,-Float::INFINITY) -> RangeError "float -Inf out of range of integer"
[1,2].fill(0,0.0/0.0)          -> RangeError "float NaN out of range of integer"
[1,2].fill(0,"a".."b")         -> TypeError "no implicit conversion of String into Integer"
[1,2].fill(0,(1..2),1)         -> TypeError "no implicit conversion of Range into Integer"
[1,2].fill(0,1,1..2)           -> TypeError "no implicit conversion of Range into Integer"
```

## Change

1. `odd_fill`'s offset-kind sets gain `TY_SYMBOL`, `TY_FLOAT` and
   `TY_STR_RANGE` for the start, and `TY_STRING`/`TY_STRBUF`/`TY_SYMBOL`/
   `TY_FLOAT`/`TY_RANGE` for the length, so those shapes route to
   `sp_arr_fill` instead of Crystal's Int-only `fill`.
2. `sp_arr_fill_start` gains a `when Float` arm that truncates (Ruby's
   `to_int`), with `RangeError` for NaN/±Infinity in Ruby's own words.
   `class RangeError` is emitted when `uses_arr_fill` is set.

## Validation

* the target emits `sp_arr_fill(["a"], "z", :s)` and agrees byte for byte;
* an 11-case probe (`/tmp/exp/fillp.rb`) over Float starts/lengths, nil, a
  String range and Inf/NaN agrees with CRuby in full.
