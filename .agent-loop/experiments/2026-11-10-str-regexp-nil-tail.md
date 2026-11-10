# 2026-11-10 — `str[regexp]` is nil on a miss (a tail read), and the Int pair form on a definite String

Item: M3, iteration 850. Frontier item (2): the other half of the nil-flow use
model — `test_string_aref_regexp_value`, REFUSED since iteration 847's
exclusion.

## Measured oracle (CRuby 4.0.9)

- `"abc"[/z/]` is nil on a miss (Crystal's `String#[](Regex)` raises), and
  `"abc".slice(/z/)` is the same read.
- `str[regexp, n]` with an INTEGER n is the n-th group of the first match (0 is
  the whole match); `str.slice(regexp, n)` the same.
- A method whose tail is such a read returns nil on a miss; a caller that
  prints it prints nil.

## Change

- The index arm marks a single-argument `String#[Regexp]` read nilable when the
  surrounding use is nil-tolerant (`g->nil_ok`) OR the read is the enclosing
  METHOD'S TAIL (`cr_tail_stmt`), where the caller decides; Crystal then spells
  it `[]?`. Other positions keep the asserting form.
- The named-capture pair arm accepts the INTEGER group-index form on a definite
  String receiver too (the earlier restriction existed only because the
  single-arg tail read crashed; it is fixed above). `c.slice(pattern, 1)` is
  likewise claimed.

## Result

`test_string_aref_regexp_value` BUILDFAIL→**PASS**, byte-identical to CRuby
(the Regexp arriving as a parameter/constant value through `[]`, `slice`, the
named forms and the miss rows). Manifest delta is 3 programs; the other two
(`test_matchdata_value_varargs_symstr`, `test_poly_string_aref_regexp`) re-ran
PASS. No PASS regression, no new DIFF.

Counts at HEAD: PASS **1,771**, DIFF 32, EXITDIFF 2, BUILDFAIL **197**, REFUSED
**7,157** (9,159 programs).
