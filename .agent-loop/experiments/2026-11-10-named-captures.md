# 2026-11-10 — named captures: `str[regexp, name]`, `str.slice(regexp, name)`, `m[name]`, and `/(?<w>…)/ =~ s`

Item: M3, iteration 847. Frontier item (2): the named-capture surface, which
`test_regexp_unknown_group_name` and `test_boxed_regexp_named_capture_index`
each needed as their only remaining obstacle.

## Measured oracle (CRuby 4.0.9)

- `s[regexp, name]` / `s.slice(regexp, name)` with a String or Symbol NAME answer
  the named capture; an UNKNOWN name raises `IndexError: undefined group name
  reference: <name>` when the pattern matched, and the read is nil when it did
  not.
- `m[name]` on a MatchData is the same rule (Crystal's `[]` raises KeyError).
- A non-String receiver with a Regexp pair (`5[/(?<x>a)/, "x"]`) raises
  `TypeError: no implicit conversion of Regexp into Integer`.
- `/(?<w>W.)/ =~ s` assigns each named capture to the LOCAL of that name (the
  MatchWriteNode), nil when the match failed.

## Change

- The String/Symbol pair arm now also claims `slice`, a definite String
  receiver, and splits the NAME form (everywhere) from the INT group-index form
  (only when the receiver is not a definite String, whose Crystal two-arg index
  has its own nil/raise shape); the `slice` → `[]` rewrite skips the regexp pair
  so it reaches this arm.
- `sp_strx_name` implements Ruby's name rule (a miss is nil, an unknown name
  after a match is the IndexError text) and records the backref; the
  `sp_strx_match_any` dispatcher raises Ruby's TypeError for a non-String
  receiver.
- A MatchData `[]` with a String name (or a mutable-String name) goes through
  `sp_md_name` instead of Crystal's raising `[]`.
- `NK_MatchWriteNode` is emitted: the call runs once, then each target local is
  bound from the per-frame slot (`SpLM.get.nil? ? nil : SpLM.name("…")`), and the
  node answers the call's value.

## Result

Two REFUSED→**PASS**, byte-identical to CRuby:
`test_regexp_unknown_group_name` (12 lines) and
`test_boxed_regexp_named_capture_index`. One BUILDFAIL→REFUSED improvement:
`test_string_aref_regexp_value` (its `c[pattern]` single-arg Regexp read still
needs Ruby's nil answer; the pair form now refuses by name at `slice` instead of
emitting a build error). Manifest delta is 28 programs; all re-ran (23 PASS, 4
BUILDFAILs held), the only transitions being those three. No PASS regression, no
new DIFF.

Counts at HEAD: PASS **1,764**, DIFF 32, EXITDIFF 2, BUILDFAIL **197**, REFUSED
**7,164** (9,159 programs).
