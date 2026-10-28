# 2026-10-28 — the array index-nil rung: three forms measured, each blocked differently

Follow-up to iteration 187 (`String#slice` landed; the array half stayed
refused). This iteration built the array half and measured it. **Nothing landed**
— every variant either cost a baselined PASS or produced a REFUSED→DIFF.

## What was built (then reverted)

1. **`sp_slice2(a, start, len) : Array(T)?`** — Ruby's `a[start, len]`: nil when
   the start is outside `[-len, len]` or the length is negative, truncating a
   length that runs past the end. A standalone probe matched CRuby on
   `a[3,1]`→[], `a[4,1]`→nil, `a[-4,1]`→nil, `a[3,0]`→[], `a[2,-1]`→nil,
   `a[2,5]`→[3], `a[1,2]`→[2,3].
2. **The nil_ok hand-off for `slice`** — `p(a.slice(3,1))` was emitted with
   `nil_ok = 0` because the "hand the flag to the call" list in `cr_emit_expr`
   names only `[]`, `min`, `max`, `gets`. Adding `slice` gave the nilable
   results their nil answer.
3. **Array Range reads nilable** — removing the `argv[0] != RangeNode`
   exclusion from the `nilable` rule makes `p a[4..]` answer Ruby's nil
   (`a[range]?`), which crystallised the earlier crash into a match.
4. **Array `slice` mapped to `[]`** again.

## The three shapes and their blocking measurements

| variant | result |
|---|---|
| Range nilable **only in nil-tolerant contexts** (the existing `nil_ok` contract) | `p a[4..]` matches; `x = a[4..]` (value position) still raises where Ruby answers nil → `array_literal_range_past_end` is a DIFF |
| Range read **always nilable** for a literal Range | both slice programs PASS, but `test_array_index_range_variable` — a baselined PASS that reads `a[range]` through a *parameter* and returns it — becomes BUILDFAIL, because its result type turns nilable |
| Range read always nilable only for **literal** Ranges | restores that PASS, but `array_literal_range_past_end` is a DIFF again (`y = a[rng]` with a variable range in a value position) |

A `sp_slice2`-only landing (the 2-arg form) cannot help either: both slice
programs also read `a[4..]`/`a[rng]` in value positions, so they stay DIFF
without the Range half.

## Conclusion

Ruby's `a[range]` never raises — it answers nil — so the faithful type is
`Array(T)?`. Making it nilable **everywhere** is a type change that costs
baselined-PASS programs whose range reads are provably in range
(`array_index_range_variable` reads through a parameter and returns the
slice); making it nilable **only where the consumer tolerates nil** cannot cover
a value position, which is exactly where `array_literal_range_past_end` needs it.
The missing fact is flow-sensitive: "this range read is used in a way that
tolerates nil, or is provably in range". That is the same class of fact as
BLOCKERS #22's emitted-union tracking, and it is not a call-arm tweak.

All four pieces were reverted (`git checkout src/codegen_crystal.c
test/crystal_emission_manifest.txt`; `bin/spinel` rebuilt from the committed
sources). Counts unchanged: PASS 1,020 adopted (1,034 expected at HEAD), DIFF 71,
BUILDFAIL 320, REFUSED 6,520.
