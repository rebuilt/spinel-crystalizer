# 2026-10-25 — String-range `step` with a non-positive count

- Date: 2026-10-25 (iteration 15)
- Corpus key / file: `test_string_range_step_block` (DIFF, fixable)
- Hypothesis: only the `step(0)` line diverges (CRuby yields the begin once and
  stops; Crystal's `Range#step(0)` loops until the block breaks). Everything
  else in the program already agrees.
- Cheapest discriminating test: emit/build/diff the target; inspect the emitted
  step call; then measure the manifest blast radius.

## Evidence

Ruby 4.0:

```ruby
n = 0; ("a".."e").step(0) { n += 1; break if n > 5 }; n   # 1
n = 0; ("e".."a").step(0) { n += 1 }; n                    # 0  (empty range)
n = 0; ("a".."e").step(-1) { n += 1 }; n                   # 0
```

Crystal: `Range#step(0)` keeps yielding the begin (the test's break stops it at
6); `step(-1)` on a String range yields nothing, which already matches.

The emitter sends a String-range `step(k) { }` to Crystal's native `step`, and
the value-position wrap answers the range.

## Change

For a String range, a block, and a **literal non-positive** count, emit
`sp_str_range_step0(range, count) { … }`, a helper appended only when used:

```crystal
def sp_str_range_step0(r : Range, by : Int, &) : Range
  return r if by < 0 || r.begin.nil?
  b = r.begin.not_nil!
  e = r.end
  if e.nil? || (r.exclusive? ? b < e : b <= e)
    yield b
  end
  r
end
```

It answers the range (Ruby's block form), yields nothing for a negative count,
and yields the begin once for zero when the range is non-empty (inclusive or
exclusive, endless included). A positive count keeps the native step, which
already agrees.

## Result

- Target: DIFF → **PASS** (all 18 lines, including `step` with no argument,
  the endless `"a"..` walk and the `"az".."bc"` succ walk).
- Manifest changed for **exactly one** program — the target — so no other
  program can move.
- 4-file string-range/step subset: 2 PASS, 1 DIFF (`string_upto_and_range`,
  unchanged), 1 BUILDFAIL (unchanged).

## Follow-up

A **runtime** count that can be zero still reaches Crystal's native `step` and
would loop until the block breaks. Routing every String-range step-with-block
through the helper would fix that at the cost of a wider emission change; the
literal case is the test's shape and the measured-safe slice.
`test_string_upto_and_range` remains DIFF (succ-based walk, numeric endpoints).
