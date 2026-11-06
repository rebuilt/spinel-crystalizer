# A poly local emitted as String: `lines`, `scan` and `dup` use the String arms

(iteration 795, 2026-11-06)

## Item

`test_share_strings_boxed_fresh_array_element_arg`
(`undefined method 'upcase!' for String`): `x = [1, "ab\ncd,ef"][1]` (cast to
String by the index emitter, analyzer type poly) then `x.lines`, `x.split`,
`x.chars`, `x.scan`, and `b = x.dup; b.upcase!`.

## Measurement

Three String arms were gated on the ANALYZER type `TY_STRING`, so a poly local
whose EMITTED type is a String did not take them:
`x.lines` fell through to Crystal's chomping `lines` (`"ab"` instead of
`"ab\n"`), `x.scan(re)` returned `Array(MatchData)` where Ruby answers Strings
(the entry's `size` was 1 instead of the match length), and the `dup` local arm
declined so `b.upcase!` had no mutable receiver.

## Change

`cr_value_emitted_string(g, recv)` recognises a receiver emitted as a Crystal
String even though the analyzer left it poly: a `TY_STRING`/`TY_STRBUF`
receiver, or a local whose only write is a fresh mixed-literal read at a
constant index selecting a StringNode (the `.as(String)` cast the index emitter
appends). The `String#lines`, `String#scan` and local `dup`-to-SpStr gates use
it, so those arms now apply to the cast local.

## Result

Manifest delta 2 programs (vs HEAD), both re-run:
`test_share_strings_boxed_fresh_array_element_arg` BUILDFAIL->**PASS**,
byte-identical to CRuby (`"ab\n"` at length 3, `"cd"` at 2, the upcase result);
`test_paren_arg_fresh_element_shared` held BUILDFAIL. No PASS regression, no new
DIFF. Gate green (`JOBS=12`; manifest PASS, inventory PASS at 32 rows, ledger
agree=108 refuse=19 diverge=2). Counts at HEAD expected: **PASS 1,708 / DIFF 32
/ EXITDIFF 2 / BUILDFAIL 220 / REFUSED 7,197**.

## Also measured and reverted

A call on a DEFINITE nil receiver (`nil.foo`) translated to Ruby's
`NoMethodError` so a `rescue` modifier runs its arm: it regressed
`test_bang_op_ruby_truthy` (`!nil` is true) and `test_safe_navigation_returns_nil`
(`nil&.foo` must short-circuit) and exposed `test_nil_rationalize_variable`
(NilClass#rationalize is `(0/1)` — the Rational gap), so it was reverted.
