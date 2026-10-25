# 2026-10-25 — error-message-text family: four different seams

- Date: 2026-10-25 (iteration 10)
- Corpus keys: `test_array_mul_negative_raises`, `test_array_negative_index_too_small`,
  `test_string_clamp_ranges`, `test_string_multiply_overflow`
- Hypothesis: the four `error-message-text` rows share one message formatter.
- Cheapest discriminating test: emit/build/diff each against live CRuby.

## Result — no shared formatter

| key | Ruby | Crystal backend | seam |
|-----|------|-----------------|------|
| `array_mul_negative_raises` | `ArgumentError: negative argument` | `ArgumentError: Negative array size: -3` | Crystal's `Array#*` text |
| `array_negative_index_too_small` | `IndexError: index -999 too small for array; minimum: -3` | `IndexError: Index out of bounds` | Crystal's `[]=` text |
| `string_clamp_ranges` | `ArgumentError` for `clamp("c","a")` | `"a"` (no raise) | Comparable#clamp range check |
| `string_multiply_overflow` | **NoMemoryError, empty stdout, exit 1** | four documented lines | oracle drift, see below |

Each needs its own runtime/message seam; there is no shared formatter.

### `string_multiply_overflow` is environmental

Running the test under this machine's oracle (`ruby 4.0.6`) gives

```
stdout: (empty)   stderr: ... failed to allocate memory (NoMemoryError)   exit 1
```

while the test's `.expected` (and the backend's current output) is the four
lines `huge: string size too big` / `neg: negative argument` / `ababab` / `""`.
`"x" * (1 << 60)` passes CRuby's overflow check and then fails in allocation;
the test was authored against a different expectation. The Crystal corpus
compares against LIVE CRuby, so no honest translation can satisfy both. The row
is reclassified **environmental** (oracle drift), not fixed by emulating a
NoMemoryError.

## Chosen item: `test_string_clamp_ranges`

Ruby's `Comparable#clamp(min, max)` raises `ArgumentError` when `min > max`;
Crystal's returns one of the bounds:

```crystal
"b".clamp("c", "a")   # Crystal: "a"   Ruby: ArgumentError
```

Change: a two-bound String `clamp` emits `sp_clamp_str(recv, lo, hi)`, a helper
appended only when used:

```crystal
def sp_clamp_str(s : String, lo : String, hi : String) : String
  if lo > hi
    raise ArgumentError.new("min argument must be less than or equal to max argument")
  end
  s < lo ? lo : (s > hi ? hi : s)
end
```

The Range forms (`"z".clamp(.."c")`, `"a".clamp("b"..)`, `"b".clamp("a"..."c")`)
already agree and keep the native path; the test's rescue prints only the class,
so the message text is Ruby's for completeness but not load-bearing here.

## Result

- Target: DIFF → **PASS** (all seven lines).
- Manifest changed for exactly two programs: the target and
  `test_clamp_string_and_range` (baselined PASS, re-run: **stays PASS**).
- 5-file clamp subset: 2 PASS, 3 REFUSED; no regression.

## Follow-up

Remaining `error-message-text` fixables are two separate helpers:
`Array#*` negative text (`test_array_mul_negative_raises`) and Ruby's `[]=`
too-small index text (`test_array_negative_index_too_small`). Each changes a
widely emitted operator, so measure its manifest blast radius first.
