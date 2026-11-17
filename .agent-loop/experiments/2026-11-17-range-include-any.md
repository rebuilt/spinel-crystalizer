# `Range#include?`/`#member?`/`#===` with an argument Crystal cannot type

Item: iteration 10's exposure, `test_range_cover_range_boxed`, whose next seam
was `x.include?(2..3)`: Crystal's `Range#includes?` compares the Range argument
with an Integer endpoint (`undefined method '>=' for Range(...)`), and
`Range#===` on a union receiver had the same shape.

## The oracle rules (probed on `ruby 4.0.9`)

    (1..10).include?(2..3)   # false   (a Range argument has no `<=>`: r_less
    (1..10).member?(2..3)    # false    treats the comparison as "greater")
    (1..10).include?(2.5)    # true
    (1..10).include?(2)      # true
    (1..10).include?("x")    # false
    (1..10).include?(:a)     # false
    (1..10).include?([2])    # false
    (1..10).include?(nil)    # false
    ("a".."c").include?("bb")   # false  -- the String#upto walk
    ("a".."c").include?(1)      # false  -- a non-String argument is false
    ("a".."c").include?(1..2)   # false
    ("a".."c") === "bb"         # TRUE   -- Range#=== is cover? semantics
    (1..10) === (2..3)          # false  -- the value test again
    (1..10) === 2               # true
    5.include?(2)               # NoMethodError "undefined method 'include?' for
                                # an instance of Integer"
    nil.include?(2)             # NoMethodError "... for nil"
    "abc".include?(1..2)        # TypeError "no implicit conversion of Range into String"

So:

* `Range#include?`/`#member?` on a **non-String** range is `r_cover_p` -- the
  same VALUE test as `cover?`, so an incomparable argument answers false;
* `Range#include?`/`#member?` on a **String** range is the `String#upto` walk
  (kept on the emitter's existing path), and a non-String argument answers
  false there;
* `Range#===` is **not** `include?`: it is always `r_cover_p` (cover?
  semantics), which matters for a String range (`=== "bb"` is true while
  `include?` is false).

## Implementation

Two gated runtime helpers (appended only when `uses_includes_any`):

* `sp_includes_any(r, x, mname)` -- `Range` -> `sp_incl_range` (false for a
  String-begin range and for a Range argument, else `sp_cover_value`); `Array`
  -> `includes?`; `Hash` -> the `sp_eql` key scan; `String` -> the substring
  test or Ruby's `TypeError`; anything else -> Ruby's `NoMethodError` naming
  `mname`.
* `sp_eqq_any(r, x)` -- `Range` -> `x.is_a?(Range) ? false :
  sp_cover_value(...)`; every other kind keeps Crystal's own `===` (Ruby's
  `Object#===`), so the claim changes no non-Range answer.

`cr_includes_needs_any(g, recv, arg, eqq)` is the gate:

* a definite numeric `Range` receiver claims every argument Crystal cannot
  compare (anything but Int/Float/BigInt);
* with `eqq`, a definite String `Range` receiver claims a foreign operand too
  (`===` is the value test there, so the old build error becomes Ruby's
  answer);
* a poly/unknown receiver claims a definite Range argument, or a mixed-literal
  element read (`[...][i]`, directly or through a local's single write) whose
  elements are never String-ish (the String-range/String-argument walk is the
  one shape the helper does not model).

`uses_cover_any`/`uses_cmp_any`/`uses_eql`/`uses_no_method_error`/
`uses_class_render_type_error` are set with the claim (Crystal has no
`TypeError` class; the existing gated declaration is reused).

## Measured result

Manifest delta is exactly 6 programs:

* `test_range_cover_range_boxed` BUILDFAIL -> **PASS**
* `test_range_case_eq_range` REFUSED -> **PASS**
* `test_range_predicate_typed_argument` REFUSED -> **PASS**
* `test_range_bad_literal_argument` REFUSED -> BUILDFAIL exposure (its next
  seam is `Range#first("x")`: Ruby's `TypeError`, Crystal's build error)
* `test_issue_2868`, `test_issue_3221` re-emit and held **PASS**

All six were re-run through `scripts/crystal_corpus.sh` (5 PASS / 1 BUILDFAIL,
byte-identical where PASS); the full agent gate is green afterwards
(agree=118 refuse=17 diverge=0), and the inventory is unchanged at 32 rows
(none of the gains was a DIFF).

Counts at HEAD: **PASS 2,038 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 107 / REFUSED
6,980**, manifest 2,179 emitted / 9,159.
