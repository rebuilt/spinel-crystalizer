# Ordered comparison of a block parameter, and Ruby's instance `===`

Target: `test/call_plan_poly_operator_override` (BUILDFAIL).

## Hypothesis

Iteration 922's `sp_rel_any` resolves an ordered comparison through an emitted
union, but its emitter gate only accepted a union PARAMETER
(`cr_is_union_param`) or a mixed-literal element read. A block parameter over
`[OrderDefault.new, OrderOwn.new, OrderChild.new].each { |x| ... }` is
`is_block_param` (NOT `is_param`) with analyzer type TY_POLY, so the gate never
fired and `x < x` was emitted natively against the element union.

## Measurements

1. Instrumented the gate (`CR_DBG_REL`) and dumped the local's flags for the
   probe `[A.new, B.new].each { |x| p(x < x) }`:
   `lv isparam=0 isblk=1 lty=poly` vs an ordinary parameter
   `isparam=1 isblk=0 lty=?`. Confirms the predicate, not the type, is the gap.
2. After widening the gate, `crystal build` still failed on the program's
   Ordered section with `expected argument #1 to 'OrderDefault#<' ... OrderOwn`:
   `OrderDefault` includes Comparable but defines only `<=>`, so
   `sp_rel_any`'s per-class arm (which only covers classes that define the
   OPERATOR themselves) had no arm for it and its `else` raises NoMethodError.
3. Probe: CRuby's Comparable#< is `rb_cmpint(self <=> other) < 0` and raises
   `comparison of X with Y failed` for a nil `<=>`, which is exactly the
   already-emitted `sp_cmp_int`/`sp_cmp_fail` pair (iteration 921).
4. One more divergence surfaced once the programs built: line 9
   (`p(x === x)` with `class CaseDefault; def ==(o) = false; end`) answered
   false while CRuby answers true. Probe:
   `a === a` is true with `==` false, `D.new === D.new` is true when
   `==` answers true, and a class that overrides BOTH `==` and `equal?` still
   answers true for `x === x` — so Ruby's instance `===` is `rb_equal`
   (identity OR `==`, the answer read for truthiness), while Crystal's
   `Object#===` is `==` alone. The same probe showed `Range#===`/`Regex#===`
   keep their own semantics, so only program classes may take the new rule.

## Conclusion

Landed as:
- `cr_is_poly_block_param`: a block parameter the analyzer typed TY_POLY joins
  the `sp_rel_any` gate;
- a Comparable-only arm in `sp_rel_any` for a class with its own `<=>` and
  `include Comparable` but no own ordered operator, spelled
  `sp_cmp_int(x <=> y, x, y) <op> 0` (unguarded for an untyped operand, the
  same `y.is_a?` narrowing as the operator arms for a concrete one);
- `sp_cmp_int`/`sp_cmp_fail` are now also emitted for `uses_rel_any`;
- `cr_emit_eqq_poly`: `===` on a POLY/union receiver dispatches at run time —
  a program class with its own `===` calls it, a program class that overrides
  `==` without any `===` answers `sp_ident(x,y) || sp_truthy(x == y)`, and
  every other runtime value keeps the previous native spelling;
- a definite-object twin of that arm for a concrete receiver.

Manifest delta 26 programs, all re-run through `scripts/crystal_corpus.sh`:
`test_call_plan_poly_operator_override` BUILDFAIL→PASS, the other 25 unchanged
(`test_poly_user_relop_no_coerce` and `test_time_cmp_nilable_operand` show as
gains against the committed 1,846 baseline but were landed by iteration 922),
0 PASS regressions, 0 new DIFF.
