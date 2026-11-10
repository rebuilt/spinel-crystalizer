# 2026-11-09 — recording `Regexp#===`: the `case ... when <Regexp>` producer

Item: M3, iteration 839. Frontier item (2): the `case ... when <Regexp>`
producer (and an explicit `re === x`), which iteration 835 had to gate as a
refusal because it left the backref stale.

## Measured oracle (CRuby 4.0.9)

- `case :hello when /h/` MATCHES and records `$~` — `Regexp#===` accepts a
  Symbol (as its String), and `:hello =~ /h/` is `0`.
- `case 5 when /5/` answers false AND CLEARS `$~` (a previous match is gone).
- Conditions are tried left to right; the subject is evaluated once.

## Change

- `SpLM.case_eq(re, x)` (gated `uses_case_eq`): a String/SpStr/Symbol subject is
  matched and recorded; any other kind records nil and answers false.
- `cr_emit_case` lowers a subject `case` to a begin/if-elsif chain when the
  program reads a backref and any when condition is a Regexp: the subject is
  bound to one temp, a Regexp condition goes through `SpLM.case_eq`, and any
  other condition keeps Crystal's `===` (the same dispatch). A case with no
  regex condition, or a program that reads no backref, keeps Crystal's `case`
  byte-identically.
- An explicit `re === x` goes through `SpLM.case_eq` when the program reads a
  backref, replacing the old refusal for a non-String operand.
- The scan no longer marks a regex `case`/`===` as an UNMODELLED producer (it
  marks the program as a backref reader instead), and `$~.nil?` is a claimed
  `$~` shape.

## Result

Two REFUSED→**PASS**, byte-identical to CRuby:
`test_case_when_dynamic_regexp` (9 lines: three `case` shapes, the top-level
`when word then p $1`, the Symbol subject, and the loop) and
`test_issue_3301_case_regex_last_match` (14 lines: `$1`/`$2` after a case, `$~`
in an else arm, `re === :sym`). Manifest delta is 6 programs; all 6 PASS (the
other four were already PASS and re-emitted at their lowered case). No PASS
regression, no new DIFF.

Counts at HEAD: PASS **1,758**, DIFF 32, EXITDIFF 2, BUILDFAIL 198, REFUSED
**7,169** (9,159 programs).
