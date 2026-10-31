# Iteration 375: String-range `member?` refused; the `upto` walk is not reproducible (1 BUILDFAIL→REFUSED)

## Hypothesis

`test_string_range_include_walk` documents that Ruby's `Range#include?`/
`#member?` on a STRING range is the `String#upto` walk, not `cover?`
(`("a".."c").include?("bb")` is false while `cover?` is true). If the walk were
reproducible with Crystal's `String#succ`, the program could pass.

## Experiments (all measured against CRuby 4.0.6)

1. Probed the walk's stepping. CRuby's range walk and `String#succ` DISAGREE:
   `("A".."c").each` yields `A..Z, [, \, ], ^, _, `, a, b, c` — its 27th element
   is `[` — while `"Z".succ` is `"AA"`. `("1".."10").each` yields `1..10`
   (succ-like carry), and `("aa".."cc").each` yields the succ chain. A first
   helper (length-aware comparison, `s.succ`) reproduced every line of the test
   except `("A".."c").include?("_")` (true in Ruby, false from the helper).
2. Two candidate rules were tried and both fail a case: "compare only at equal
   lengths" fails the uppercase range; "byte increment at equal lengths" fails
   `("1".."10").include?("10")`. CRuby's exact stepping is encoding/flag
   dependent inside `rb_str_upto_each`, so the walk cannot be reproduced with
   Crystal's `String#succ`.
3. A refusal covering BOTH `include?` and `member?` on a String range was
   measured and narrowed: it also refused `test_range_string_cover`, a
   baselined **PASS**, so only `member?` (which has no Crystal spelling at all —
   Crystal's Range has `includes?`, i.e. cover?) is refused.

## Result

Manifest delta is exactly one program: `test_string_range_include_walk`
BUILDFAIL→**REFUSED**. No PASS change, no regression, no new DIFF.

Full gate: `JOBS=12 bash scripts/crystal_agent_gate.sh` → GATE: green.

## Conclusion

`member?` on a String range is named instead of shipped as a build error; the
`upto` walk stays a BLOCKERS entry (`include?` keeps its current behaviour,
which the passing `test_range_string_cover` relies on).

Expected at HEAD: PASS 1,260, DIFF 66, BUILDFAIL 292, REFUSED 6,319.
