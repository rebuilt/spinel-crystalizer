# 2026-10-25 — negative MatchData index reaches groups only

- Date: 2026-10-25 (iteration 28)
- Corpus key / file: `test_matchdata_index_bounds` (DIFF, regexp)
- Hypothesis: one negative-index rule differs.
- Cheapest discriminating test: emit/build/diff the target.

## Evidence

```
Ruby:    "hello".match(/(l)(o)/)  m[-3] -> nil    (3 groups? no: 2 groups)
Crystal: m.not_nil![-3_i64]?              -> "lo" (the whole match, slot 0)
```

Ruby's negative MatchData index reaches the **capture groups only**: with `n`
groups, `-1..-n` are valid and `-n-1` (the whole-match slot) is nil. Crystal's
`[]?` counts from the whole array, so `-(n+1)` answers the whole match. The
probe also confirms the no-group case: `"abc".match(/b/)[-1]` is nil in Ruby
(size 1, no groups).

Everything else in the program (positive index, range slices, `m[0,2]`,
beginless/endless bounds) already matched.

## Change

In the MatchData index arm, a **negative integer literal** index in the
nil-tolerant read form emits `sp_matchdata_neg(m.not_nil!, i)`, a helper
appended only when used:

```crystal
def sp_matchdata_neg(m : Regex::MatchData, i : Int64) : String?
  return nil if i < -(m.size - 1)
  m[i]?
end
```

`m.size - 1` is the group count; the cutoff is exactly Ruby's
groups-only negative range. Positive and named indices keep the existing
`[]?`/`[]` emission (a dynamic negative index is a documented follow-up).

## Result

- Target: DIFF → **PASS** (all 11 lines).
- Manifest changed for exactly one program — the target.
- 2-file subset: 1 PASS, 1 REFUSED (unchanged).

## Follow-up

A negative index supplied by a variable (`i = -3; m[i]`) still takes `[]?` and
can answer the whole match; routing every integer index through the helper
would fix that at a wider emission cost.
