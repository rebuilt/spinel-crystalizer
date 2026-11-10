# 2026-11-09 — `start_with?` with a Regexp on a mutable/poly receiver

Item: M3, iteration 834. Frontier item (2): the last recorded 832 exposure,
`test_boxed_start_with_regexp` (REFUSED→BUILDFAIL at 832).

## Measured oracle (CRuby 4.0.9)

- `start_with?` accepts String and Regexp candidates; `end_with?` accepts only
  String (`"abc".end_with?(/b/)` is `TypeError: no implicit conversion of
  Regexp into String`). Any other kind (Symbol, Integer) is
  `TypeError: no implicit conversion of <Class> into String`.
- A REGEXP candidate is anchored at the start: `"abc".start_with?(/b/)` is
  false, and the attempt RECORDS `$~` — the match on success, nil on a miss
  (it clears a previous match). A String candidate neither sets nor clears
  `$~` (measured: a miss and a hit both leave an earlier match in place).
- `Symbol#start_with?`/`#end_with?` exist (Ruby 3.2+) and behave as the Symbol's
  string. Ruby also raises NoMethodError for an Integer receiver.
- Candidates are tried left to right and the call stops at the first true.

## Change

- A new arm claims `start_with?`/`end_with?` when the receiver is a mutable
  SpStr, a Symbol, or a poly/unknown value (a plain String receiver keeps its
  existing Crystal overload path) and — for the poly case — the program defines
  no method of that name (a block parameter over user classes keeps its own
  dispatch; that gate was added after the first attempt regressed
  `test_share_strings_builtin_fallback_arguments` PASS→DIFF).
- The call is emitted as `(begin __spsN = SpLM.sw_subject(recv, name); (c1 || c2 …) end)`:
  a regexp candidate goes through `SpLM.sw_re` (anchored match, records the
  attempt), a String candidate through `sw_str`/`ew_str`, and any other kind
  through `sw_bad` (Ruby's TypeError text). Gated prelude helpers
  (`uses_prefix_re`), with `SpNamedError` carrying the Ruby class names.

## Result

`test_boxed_start_with_regexp` BUILDFAIL→**PASS**, byte-identical to CRuby
(12 lines: string/regex/mixed candidates, the Symbol receiver, and `$~[1]` from
the `start_with?(/H(e)/)` attempt). Manifest delta is 3 programs; all 3 re-ran
PASS (`test_issue_3254` and `test_loop_yield_root` hold). No PASS regression, no
new DIFF.

Counts at HEAD: PASS **1,751**, DIFF 32, EXITDIFF 2, BUILDFAIL **198**, REFUSED
7,176 (9,159 programs).
