# 2026-11-01 — `include Comparable` / `include Math` in a class body (9 PASS)

## Item

Two clusters of REFUSED/BUILDFAIL programs hinge on a class-body mixin:

- `include Comparable` is a build error in Crystal, whose Comparable is generic
  (`Comparable(T)`); the emitter's include walk only emitted user modules and
  silently skipped (or refused) builtins.
- `include Math` inside a class was skipped, so a bare `PI` in the class body did
  not resolve. `SomeModule.class` also rendered `Class`, where Ruby answers
  `Module`.

## Change

- `cr_include_decl` (which now takes the owning `ClassInfo`, because the class
  body has no `cur_class`) handles `include Comparable`: emit
  `include Comparable(<Class>)` when the class defines (or inherits) `<=>`;
  when it does not, the include alone cannot satisfy Crystal's abstract
  `<=>`, so emit the include plus a `<=>` that raises NoMethodError, matching
  Ruby's use-site failure for a class with no spaceship.
  The include is deliberately NOT emitted (the statement goes back to the
  refusal path) when:
  - the includer is `Object` (Ruby gives Comparable to every object; the
    Crystal reopen would change global dispatch),
  - the class defines `<=>` and has subclasses (a heterogeneous sort then needs
    `sp_cmp_any`, which has no user-object arm — a parked rung),
  - the `<=>` can answer nil (return type nullable / contains a `NilNode`), where
    Ruby raises ArgumentError at the comparison and a generic Comparable would
    silently diverge.
- `include Math` in a class is emitted as Crystal's own `include Math` (PI/E
  resolve lexically, verified), while `Kernel` stays a no-op marker.
- `SomeModule.class` on a user module answers `SpClassName.new("Module")`, the
  Ruby class value, instead of Crystal's `Class`.

## Result

Manifest delta is 10 programs: **9 PASS gains** — seven REFUSED→PASS
(`test_call_plan_comparison_target`, `test_case_when_object_value_eq`,
`test_comparable_clamp_exclusive_range`, `test_comparable_clamp_object_range`,
`test_is_a_builtin_module_of_subclass_in_inherited_method`,
`test_issue_3189`, `test_range_object_bounds_limit`) and two BUILDFAIL→PASS
(`test_class_includes_builtin_module`, `test_const_builtin_mixin_presence`) —
plus one REFUSED→BUILDFAIL exposure (`test_multi_assign_ivar_type`). The first
cut emitted the include unconditionally and produced four new DIFFs
(`test_comparable_nil_spaceship`, `test_comparable_object_reopened`,
`test_issue_3188`, `test_poly_eq_nil_user_eq`); the guards above leave all four
REFUSED, so no new DIFF lands. No baselined PASS changed status.

Agent gate green; ledger agree=107 refuse=19 diverge=2.

## Conclusion

Land it. Expected at HEAD: **PASS 1,364**, BUILDFAIL 338, REFUSED 7,350.
