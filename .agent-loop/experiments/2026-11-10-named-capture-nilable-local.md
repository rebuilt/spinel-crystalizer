# 2026-11-10 — a named-capture binding is a nilable local

Item: M3, iteration 849. Frontier item (2), the first half of the nil-flow use
model: the `String | Nil`.upcase seam that iteration 848's exposure
`test_regexp_named_capture_match` hit.

## Measured oracle (CRuby 4.0.9)

A `/(?<w>…)/ =~ s` binding is a String when the group participated and nil
otherwise. Ruby raises NoMethodError at a receiver use of the nil; a print or a
nil test just sees nil.

## Change

The MatchWriteNode arm binds each target local from `(SpLM.get.nil? ? nil :
SpLM.name("…"))` — a `String?`. It now registers the target local in the
existing `nilable_locals` pin when NOT every read of it is nil-safe
(`cr_all_reads_nil_safe`), exactly the rule the pop/shift, `IO#read` and
user-method-tail bindings already use: a receiver read then asserts `.not_nil!`
(Ruby's NoMethodError on nil) while a nil-safe read keeps the plain nilable
value.

## Result

`test_regexp_named_capture_match` BUILDFAIL→**PASS**, byte-identical to CRuby
(the MatchWriteNode `if` bodies, `word.upcase`/`word.length`, the interpolation
with two captures, the non-participating `b` printed as nil, the value-position
ternary and the no-match tail). Manifest delta is exactly 1 program. No PASS
regression, no new DIFF, and the iteration-848 exposure is retired.

Counts at HEAD: PASS **1,770**, DIFF 32, EXITDIFF 2, BUILDFAIL **198** (one is
848's remaining `class_eval` exposure), REFUSED **7,157** (9,159 programs).
