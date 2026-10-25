# 2026-10-25 — string-range family: three separate seams

- Date: 2026-10-25 (iteration 14)
- Corpus keys: `test_str_clamp_range_var`, `test_string_range_step_block`,
  `test_string_upto_and_range`
- Hypothesis: the three string-range rows share one Range-to-String lowering.
- Cheapest discriminating test: emit/build/diff each against live CRuby.

## Result — three different seams

| key | divergence | seam |
|-----|-----------|------|
| `str_clamp_range_var` | only the rescued message: `"Can't clamp an exclusive range"` vs Ruby `"cannot clamp with an exclusive range"` | clamp message text |
| `string_range_step_block` | `("a".."e").step(0) { }` runs 6 times until the test's break; Ruby yields the begin once and stops | String range step semantics |
| `string_upto_and_range` | block form returns nil instead of the receiver; all-digit endpoints (`"9".."11"`) don't walk numerically; `"9".upto("11").to_a` is empty | `String#upto` / String range `succ` walk |

Only the first is a message-text fix; the other two are behavioural lowering
work.

## Chosen item: `test_str_clamp_range_var`

Everything else in that program already agrees (inclusive range variable,
beginless, endless, exclusive-endless, `Integer`/`Float` ranges, a range from a
method call). Crystal's `Comparable#clamp(Range)` raises the right class for an
exclusive range with an end, only with a different message:

```crystal
"z".clamp("b"..."d")   # ArgumentError: Can't clamp an exclusive range
```

Change: a String receiver with one String-Range argument emits
`sp_clamp_str_range(recv, range)`, a helper appended only when used:

```crystal
def sp_clamp_str_range(s : String, r : Range) : String
  if r.exclusive? && !r.end.nil?
    raise ArgumentError.new("cannot clamp with an exclusive range")
  end
  s.clamp(r)
end
```

An exclusive range with no end (`"a"...`) does not raise; Crystal clamps from
below, which is Ruby's answer.

## Result

- Target: DIFF → **PASS** (all 13 lines).
- Manifest changed for exactly three programs: the target and the two
  already-PASS clamp programs (`clamp_string_and_range`,
  `string_clamp_ranges`). Both were re-run and **stay PASS**.
- 5-file string-range subset: 3 PASS, 2 DIFF (the other two family rows,
  unchanged).

## Follow-up

`test_string_range_step_block` needs CRuby 4.0's step-zero rule (yield the
begin once, stop) plus the range as the block form's value — one lowering.
`test_string_upto_and_range` needs the succ-based `String#upto`/range walk,
including the all-digit numeric endpoints and the exclusive flag. Both are
separate items, not this message fix.
