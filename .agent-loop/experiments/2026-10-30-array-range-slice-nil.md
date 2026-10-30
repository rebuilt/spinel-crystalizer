# Array range/start-len reads answer nil (iteration 297)

## Hypothesis

The `slice` refusal bucket (`array_slice_start_oob_nil`,
`array_literal_range_past_end`) is really the Array index read: Ruby answers
nil when a range starts outside [-size, size] or a `[start, len]` pair has a
negative length or an out-of-range start, while the emitter's fresh reads use
Crystal's raising `[]`.

## Probe (CRuby 4.0.6 vs Crystal 1.21)

```
Crystal a[start, len]?   [3,1]->[]  [4,1]->nil  [-4,1]->nil  [3,0]->[]
                         [2,-1]->ArgumentError (Ruby: nil)
Crystal a[range]?        [4..]->nil [-9..]->nil [4..6]->nil [2..0]->[]
                         [..1]->[1,2] [3..]->[] [0...3]->[1,2,3]
Ruby                     all of the above agree except the negative count
```

## Change

- An Array read with a literal OR variable Range index in a nil-tolerant
  position takes `[]?` (the stale "Crystal defines no []? for a Range" note is
  gone).
- A `[start, len]` pair with two Integer operands in a nil-tolerant position
  takes `sp_arr_slice2`, which answers nil for a negative length and otherwise
  delegates to `[]?`.
- A constant-length array with a literal range whose START is provably outside
  [-size, size] takes `[]?` (Ruby's nil), next to the existing single-index
  fold.
- `Array#slice` (not only String#slice) routes through the index read, so its
  nil answers follow the same rules.

## Result

Measured over the 8 programs whose emission changed:

```
REFUSED -> PASS      test_array_slice_start_oob_nil
REFUSED -> DIFF      test_array_literal_range_past_end
REFUSED -> BUILDFAIL test_splat_into_fixed_arity_builtin
```

The DIFF is the program's *variable* range read assigned to a local with two
writes (`x = a[4..]` then `x = a[rng]`): the first write is a maybe-missing read
but the second is emitted without nil-tolerance, so it still raises. Recorded
for the next re-baseline. No PASS lost. Expected at HEAD: **PASS 1,197**, DIFF
57, BUILDFAIL 329, REFUSED 6,356.
