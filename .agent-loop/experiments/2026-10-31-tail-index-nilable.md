# Iteration 383: the tail `[]?` rule regresses four PASSes (reverted)

## Hypothesis

Iteration 382 showed `test_case_nilable_int_subject` builds with the nilable-case
lowering and then diverges only on `fetch`'s `@code[i]` out-of-range read. If a
method whose TAIL is an array index read emitted `[]?` (Ruby's nil for an
out-of-range index), the method's answer would carry the nil and the case
lowering would see it.

## Experiment

Rule: `id == g->tail_value && argc == 1 && index is not a literal/range &&
ty_is_array(rt)` → emit the `[]?` form. Manifest delta 18 programs; a targeted run
over exactly those gives **four PASS regressions**:

- `test_array_index_range_variable` PASS→BUILDFAIL
- `test_issue_2887` PASS→BUILDFAIL
- `test_poly_int_bitops_auto_unify` PASS→BUILDFAIL
- `test_range_index_unbounded_receiver` PASS→BUILDFAIL

Those methods' answers are consumed concretely, so a nilable return type breaks
them; the nil has to be consumed at the CALLER, which is the parked
nil-flow-through-returns rung. Reverted.

## Result

No source change. The nilable-case lowering (iteration 382) still needs the
caller-side nil flow, not a blanket tail rule. Counts hold: PASS 1,262, DIFF 66,
BUILDFAIL 291, REFUSED 6,318.

## Conclusion

Two rules were measured for this program and both are wrong alone: the case
lowering creates a new DIFF, the tail `[]?` rule regresses four PASSes. The
program needs the nil-flow-through-returns model before either is useful.
