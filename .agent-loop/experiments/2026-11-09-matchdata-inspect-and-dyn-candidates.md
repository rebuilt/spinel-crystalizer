# 2026-11-09 — Ruby's MatchData#inspect and printed `$~`; start_with? dyn candidates

Item: M3, iteration 836. Frontier item (2): the gated `Regex::MatchData#inspect`
renderer, unblocking the `$~`-printing programs.

## Measured oracle (CRuby 4.0.9)

- `p "ab".match(/(a)(b)/)` → `#<MatchData "ab" 1:"a" 2:"b">`.
- With ANY named group the MatchData lists ONLY the named groups:
  `/(?<x>a)(b)/` → `#<MatchData "ab" x:"a">`, and a non-participating named
  group prints `x:nil`.
- A nil match prints `nil` (Crystal already does that for `nil`).

## Change

- `uses_md_render` gates a `struct Regex::MatchData` reopen whose `inspect(io)`
  renders Ruby's form (whole match, then the numbered groups, or the named
  groups in index order when the pattern has any).
- A `$~` that is a `p`/`puts`/`print`/`pp` argument is now claimed (like the
  iteration-832 index read) and sets `uses_md_render`; the same for a printed
  0-argument `Regexp.last_match`.
- `start_with?` candidates whose type is poly/unknown go through the new
  `SpLM.sw_dyn`/`ew_dyn` (runtime kind dispatch: Regex records the backref,
  String/SpStr compares, anything else raises Ruby's TypeError). TY_STRING
  receivers are now claimed too (only for the mixed/regex shapes the earlier
  all-String arm leaves alone), and `!~` joins `match_producer_unmodelled`
  because it runs the same match and is not recorded.

## Result

Two REFUSED→**PASS**, byte-identical to CRuby:
`test_start_with_regexp_later_match` (23 lines: every `start_with?` shape,
`$~`/`$1` prints and the Regexp values) and `test_regexp_new_literal`.
One recorded REFUSED→BUILDFAIL exposure:
`test_boxed_string_regexp_index` now emits but fails on its next seam, a Regexp
index (`s[/re/]`) on a union receiver (`sp_slice_any` has no union arm).
Manifest delta is 22 programs; all 22 re-ran (17 PASS, `test_case_when_matcher_any_subject`
keeps its baselined structural DIFF, the other 4 keep their BUILDFAILs). No PASS
regression, no new DIFF.

Counts at HEAD: PASS **1,755**, DIFF 32, EXITDIFF 2, BUILDFAIL **199** (one is
this iteration's recorded exposure), REFUSED **7,171** (9,159 programs).
