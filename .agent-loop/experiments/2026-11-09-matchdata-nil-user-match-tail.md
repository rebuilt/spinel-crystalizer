# 2026-11-09 — the MatchData|Nil chain, first half: a user method's `match` tail

Item: M3, iteration 829. Frontier item (3): "the `MatchData | Nil` chain after a
match/find miss". Two corpus programs carry it:

- `test_poly_match_interp_pattern_user_claimed` — first error
  `undefined method '[]' for Nil (compile-time type is (Regex::MatchData | Nil))`
  at `find(both[1], 7)[1]`.
- `test_regexp_empty_iteration_capture` — first error `undefined method 'begin'
  for Nil (compile-time type is (Regex::MatchData | Nil))` at
  `"a".match(/(a?)*/).begin(1)`.

## Experiment

Hand-patched emitted Crystal, receiver asserted with `.not_nil!`:

- target 1 then needed a SECOND seam: `rate`'s `m[1].to_i` emits
  `sp_to_i_any(sp_matchdata_get(m, 1))`, and `sp_matchdata_get` answers a boxed
  `SpValue` while `sp_to_i_any` had no `SpValue` arm → runtime
  `NoMethodError: undefined method 'to_i' for an instance of SpValue`.
- target 2's `.begin` assert builds, but its `"ab".split(/(a?)*/, -1)` line then
  answers `["", "", "b"]` where CRuby answers `["", "", "b", "", ""]`. Ruby's
  negative-limit rule keeps the trailing empty fields that a zero-width-capable
  pattern produces (measured: `/a*/` on `"ab"` → 3 fields, `//`/`/(?:)/` → one
  trailing empty, `/(a?)*/` → two). Crystal's `split` strips them all, so this
  program needs a Ruby-faithful split port (lib/sp_re.c's `sp_re_split_limit`
  is the reference) — a separate rung.

The split port is deliberately NOT landed here: emitting the assert for it would
turn its BUILDFAIL into a DIFF (wrong output), which is worse than the honest
build failure.

## Change

1. `cr_call_tail_is_match`: a USER method (not a direct builtin `match` call)
   whose statement tail is a `match` call answers `MatchData | Nil`; in
   `cr_emit_recv`'s nil-assert chain it appends `.not_nil!` (Ruby raises
   NoMethodError on the nil at the same place).
2. The gated `uses_to_i_any` block gains an `SpValue` overload that unboxes and
   answers a String's lenient scan, Int/Float's int, nil → 0, else Ruby's
   NoMethodError naming the underlying class. This is the boxed read a MatchData
   helper returns.

A direct builtin `match` receiver is excluded on purpose: its only corpus
program needs the split rung too, so it stays a BUILDFAIL rather than becoming a
wrong answer.

## Result

`test_poly_match_interp_pattern_user_claimed` BUILDFAIL→**PASS**, byte-identical
to CRuby (verified directly and through the corpus harness). Manifest delta is
exactly 10 programs (the 9 other `sp_to_i_any` users re-emit the helper block,
plus the target); all 10 re-ran: 8 PASS held, 2 BUILDFAIL held, the target the
only transition. No PASS regression, no new DIFF.

Counts at HEAD: PASS **1,743**, DIFF 32, EXITDIFF 2, BUILDFAIL **199**, REFUSED
7,183 (9,159 programs).
