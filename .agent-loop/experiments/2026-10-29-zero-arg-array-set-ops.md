# Zero-argument Array set operations (iteration 263)

## Question

The refusal frontier's per-name tail (rebuilt from the raw `spinel-crystal-why:`
lines of the newest run's first-obstacle programs) lists four zero-argument
Array names with no Crystal spelling: `difference`, `intersection`,
`fetch_values`, `union`. Two programs are sole-obstacle on them
(`test_array_zero_arg_set_ops`, `test_crashers_536`). Are the no-argument forms
exact translations, and does landing them expose anything behind the refusal?

## Probe (CRuby 3.x vs Crystal 1.21)

```
ruby -e 'a=[1,2,3]; p a.difference; p a.intersection; p a.fetch_values; p a.union
         p [1,1,2].difference; p [1,1,2].intersection; p [1,1,2].union; p [].difference'
=> [1, 2, 3] / [1, 2, 3] / [] / [1, 2, 3] / [1, 1, 2] / [1, 1, 2] / [1, 2] / []
```

So `difference`/`intersection` with no other array are shallow copies (they keep
duplicates), `fetch_values` with no keys is an empty Array, and `union` dedupes.

Crystal has none of the four names. `Array#dup` is the shallow copy, `uniq` the
dedup. `uniq` compares with `==`, Ruby dedupes with hash/eql?, and 2 vs 2.0 is
the one place they disagree (`[1, 2].union([2.0])` keeps 2.0 in Ruby), so the
`union` spelling is gated to the homogeneous scalar kinds where the two agree.

## Result

`test_array_zero_arg_set_ops` PASS (byte-identical). `test_crashers_536` no
longer refuses, and then CRASHES: `[].sample` emitted `Array(SpValue).new.sample`,
which raises `IndexError: Can't sample empty collection` where CRuby answers nil.
The `sample` arm was already allowlisted, so the crash had been hidden behind the
`union` refusal. An empty array LITERAL now answers `nil` (a constant, so the
translation is exact); a non-empty sample keeps its existing path. With that,
`test_crashers_536` PASSes too.

Manifest delta is exactly two programs, both REFUSED→PASS. A 87-program subset
(every corpus file mentioning `.sample`/`.union`/`.difference`/`.intersection`/
`.fetch_values`) reports the same two status changes and no PASS lost.

Expected at HEAD: **PASS 1,126**, DIFF 64, BUILDFAIL 323, REFUSED 6,424.
