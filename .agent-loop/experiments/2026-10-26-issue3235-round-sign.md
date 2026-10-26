# 2026-10-26 — `test_issue_3235`: parens are not the blocker, Float#round is

- Date: 2026-10-26 (driver iteration 2 / loop 43)
- Corpus key: `test_issue_3235` (BUILDFAIL)
- Hypothesis (from the old STATE note): parenthesizing the block-call receiver
  is a cheap PASS.
- Cheapest discriminating test: parenthesize `cr_emit_recv`'s block-call
  receivers, build/run the target, then revert.

## Result

Parenthesizing makes the program parse (BUILDFAIL -> builds), but it then
**DIFFs**: Ruby 4.0's `Float#round(ndigits)` is decimal/dtoa-style and treats
tiny values asymmetrically:

```
(-0.0001).round(2) -> 0.0     (-0.001).round(1) -> 0.0
(-0.004).round(1)  -> -0.0    (-0.04).round(1)  -> -0.0
```

while Crystal's `.round(n)` answers `-0.0` for all of them. Converts a build
error into a silently wrong answer — refused, per the honesty rule. The
`cr_node_is_blockcall` comment already recorded this decision.

Also measured while testing the same batch: `test_string_range_walk_upto` HANGs
once it parses (`"a".."zzz"` walk), so that one needs the long String-range
walk, not parens.

Reverted; the row stays BUILDFAIL. `BLOCKERS.md` records the unblock (a Crystal
port of CRuby's decimal `round`, e.g. from `lib/sp_core.c`'s
`sp_float_round_ruby`) and the paren batch that must land with it.

## Also re-tried: the array-underfill masgn gate

The broad underfill gate was re-tried with `rn > 0` (excluding the empty-array
value the analyzer gives destructuring block parameters, the shape that
regressed 22 PASSes in iteration 39). The manifest changed for only
`test_massign_underfill_nil` and `test_multi_assign_array_underfill`, and both
kept their baseline status: the former still fails on its `a, *b, c = [...]`
splat line (undeclared `b`), the latter is the nil-extension DIFF. No gain, so
the source was reverted; the splat implementation is the actual unblock for the
underfill program.
