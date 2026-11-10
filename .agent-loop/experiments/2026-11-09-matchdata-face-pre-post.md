# 2026-11-09 — the MatchData face of `$~` (pre_match / post_match / to_s)

Item: M3, iteration 843. Frontier item (2): the `$~` method surface.

## Measured oracle (CRuby 4.0.9)

- `$~.pre_match` / `$~.post_match` are the text before/after the match and
  `$~.to_s` is the whole match — the same registers `` $` ``/`$'`/`$&` read.
- `$~.size` is Ruby's named-group-only count, but a MatchData read out of a
  local (`m1[3]` on an unmatched group) has its own nil semantics that the
  emitter does not model yet, so `$~.size` was left out of this rung.
- `$~` in a program whose METHODS match needs a per-frame slot: the SpLM slot
  is per program, so a callee's match would clobber the caller's backref.

## Change

- Call arms for `$~.pre_match` → `SpLM.pre`, `$~.post_match` → `SpLM.post` and
  `$~.to_s` → `SpLM.get.not_nil![0]` (all from the existing SpLM helpers).
- `cr_scan_last_match` records `match_in_method` when a match producer
  (`=~`, `!~`, `match`, `match?`, `gsub`, `sub`, `scan`, `===`) runs inside a user
  method; the FACE arm is gated on it, so a program that mixes method-local
  matches with reads keeps its named refusal. (A blanket gate on every backref
  read was measured first and REGRESSED `test_regexp_new_literal` PASS→REFUSED
  — its top-level match follows the method call, so the per-program slot is
  correct there; only the new face arm needed the guard.)

## Result

`test_match_tilde_pre_post` REFUSED→**PASS**, byte-identical to CRuby (all
five lines, including `$~.pre_match == $\`` and `$~.post_match == $'`).
`test_regexp_globals_saved_frame_gc` (the first attempt's REFUSED→DIFF) stays
refused. Manifest delta is exactly 1 program. No PASS regression, no new DIFF.

Counts at HEAD: PASS **1,760**, DIFF 32, EXITDIFF 2, BUILDFAIL 198, REFUSED
**7,167** (9,159 programs).
