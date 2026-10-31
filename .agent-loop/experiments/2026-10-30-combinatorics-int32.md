# Crystal's combinatorics take an Int but index with Int32 (iteration 327)

## Hypothesis

Three BUILDFAILs share `argument #1 of yield expected to be Int32, not Int64`,
raised from Crystal's own stdlib:

```
In /usr/share/crystal/src/indexable/mutable.cr:194
    unsafe_put(start + i, yield start + i)
```

The trace (`--error-trace`) ends at the emitter's own line:
`Array(Int64)#repeated_combinations(Int64)` → `each_repeated_combination(Int64)`
→ `indices.fill(i, size - i) { ii }`, where `indices` is an `Array(Int32)` and
`size - i` is an Int64. So Crystal's combinatorics accept an `Int` size but
index with Int32 internally: an Int64 size does not build.

## Fix

The `combination`/`permutation`/`repeated_combination`/`repeated_permutation`
arm already emits Crystal's plural spelling; the count is now narrowed with
`.to_i32` when it is an integer. Ruby's size is unbounded, so this is exact for
every representable corpus size and raises OverflowError past 2^31 instead of
shipping a program that does not build.

## Result

Manifest delta is 8 programs (3 baselined PASS, 5 BUILDFAIL); a targeted run
over exactly those keeps all 3 PASSes and gives:

| program | before | after |
|---|---|---|
| `test_gc_rooted_builders` | BUILDFAIL | **PASS** |
| `test_array_nil_bit_after_shift_and_backtrack` | BUILDFAIL | DIFF |

The DIFF is the parked nil-extension rung, not the count: the program opens with
`a[2 + n] = 2.5` on a one-element array, which Ruby pads with nil and Crystal
raises IndexError on — exposed only now that the program builds. The other three
stay BUILDFAIL on their own next gaps (`c[c.size() + 1] = 9` on a nilable array,
`reduce` into a boxed Hash). No baselined PASS regressed. Expected at HEAD:
**PASS 1,227**, DIFF 66, BUILDFAIL 341.
