# 2026-11-09 — a PER-FRAME `$~` slot (Ruby's backref is per method invocation)

Item: M3, iteration 844. Frontier item (2): the per-scope backref slot.

## Measured oracle (CRuby 4.0.9)

- Ruby's `$~`/`$1`..`$9`/`$&` are per FRAME: a method's match never clobbers
  its caller's backref (`def outer(t); t =~ /(\d)(\w)/; inner(t); [$1, $2] end`
  reads OUTER's groups after `inner` matched).
- A fresh frame starts with no backref (nil).

## Change

- The gated `SpLM` module keeps a slot per emitted SCOPE instead of one program
  global: `@@slots = {} of Int32 => Regex::MatchData?`, `@@cur`, and
  `at(sid)`. Every SpLM operation reads/writes the selected slot.
- Every emission site that touches the slot now selects its frame first
  (`(begin SpLM.at(<sid>); … end)`, or a `SpLM.at(<sid>)` line at the top of a
  lowered `case`): the `$~` global read, `$n`/`$&`/`` $` ``/`$'`/`$+`, the
  `Regexp.last_match` arms, the MatchData face (`pre_match`/`post_match`/
  `to_s`), the `=~`/`match` producer wrap, the `case … when <Regexp>` /
  `re === x` lowering, the `start_with?` helpers, `gsub`/`sub` with a Hash
  replacement, and the String index/match/slice helpers. `cr_sp_sid` maps a
  node to its scope index (`comp_scope_of`; blocks share their method's scope,
  which is Ruby's rule).
- The iteration-843 `match_in_method` gate on the `$~` face is removed: with a
  per-frame slot the method-local match no longer clobbers the caller, so the
  face can be claimed there (measured: `test_regex_globals_saved_frame_gc`,
  which was REFUSED→DIFF under the global slot, is now byte-identical).

## Result

One REFUSED→**PASS**: `test_regex_globals_saved_frame_gc` (its two-frame
`$1`/`$2` and `$~.pre_match` after a callee's match and its GC churn). Manifest delta is 61 programs (every SpLM user plus the helper users);
all 61 re-ran: 53 PASS, 7 BUILDFAILs and the baselined structural DIFF held, the
only transition being this gain. No PASS regression, no new DIFF.

Counts at HEAD: PASS **1,761**, DIFF 32, EXITDIFF 2, BUILDFAIL 198, REFUSED
**7,166** (9,159 programs).
