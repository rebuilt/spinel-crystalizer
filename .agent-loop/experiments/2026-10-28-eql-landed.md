# 2026-10-28 — `eql?` landed (+8 PASS), with the string-literal identity guard

## Measurement

A rebuilt scan found **17 sole-obstacle programs** whose only refusal is
`eql?` (Ruby's `==` plus class strictness for numerics, structural for
containers — Crystal's `==` already gives the container part).

## Design

`eql?` was removed from the blanket refusal list and now emits a conditionally
appended `sp_eql(a, b)`:

```crystal
def sp_eql(a, b) : Bool
  if (a.is_a?(Int) || a.is_a?(Float)) && (b.is_a?(Int) || b.is_a?(Float))
    a.class == b.class && a == b
  elsif a.is_a?(Range) && b.is_a?(Range)
    sp_eql(a.begin, b.begin) && sp_eql(a.end, b.end) &&
      a.excludes_end? == b.excludes_end?
  else
    a == b
  end
end
```

The numeric arm is Ruby's no-coercion rule (`1.eql?(1.0)` false). The Range arm
was added after the first measurement: Ruby's `Range#eql?` compares the
endpoints with `eql?` **and** the end exclusivity, so `(0..1.0).eql?(0..1)` is
false even though `==` answers true — without it `test_range_float_end_eql` was
a new DIFF.

## The second DIFF, and the guard that removed it

`test_eql_equal` became a DIFF for a reason that has nothing to do with `eql?`:
it compares plain **string literals** with `equal?`
(`s = "x"; t = "x"; s.equal?(t)`). Ruby makes every literal a distinct frozen
String (false); Crystal interns literals, so `same?` answers true. That is a
latent divergence in iteration 172's `equal?` arm, surfaced only now that the
program gets past its `eql?` refusal.

Two broader guards were measured first and rejected because they took
baselined-PASS programs with them: refusing every `TY_STRING` operand (3 PASS
lost) and refusing only when both operands are `TY_STRING` (2 lost). The landed
rule is narrow and semantic: **refuse identity between two literal-derived
strings** (`cr_str_literal_value`: a String literal, or a local whose only write
in its scope is one). Crystal's interning cannot answer Ruby's identity for
those; every other string shape keeps the arm.

## Result

- 17-program `eql?` list: **8 PASS / 0 DIFF / 1 REFUSED
  (`test_eql_equal`) / 8 BUILDFAIL**;
- the 7 baselined-PASS programs that call `equal?` all still PASS;
- the 8 programs iteration 172/180 landed still PASS.
- Manifest diff: 16 programs, none of them a baselined PASS.

Newly PASS: `eql_on_chain_result`, `matchdata_index_eq`, `range_equality`,
`range_float_end_eql`, `regexp_eq_non_regexp`, `regexp_equality_options`,
`struct_value_equality`, `symbol_eql_equal_poly`.

Expected adopted-relative counts: **PASS 1,028**, DIFF 71, BUILDFAIL 316,
REFUSED 6,529.
