# 2026-11-01 — a user-class comparator for `sp_cmp_any` (1 PASS)

## Item

`sp_cmp_any` (the poly-array sort comparator) had no user-object arm: a
heterogeneous array of user classes reached the final
`raise ArgumentError("comparison of X with Y failed")`, so
`test_issue_3188`'s `[Rectangle, Square].sort` failed at run time even though
`Shape#<=>` is defined. The comparison is user code (`area <=> other.area`),
which the boxed dispatch cannot reach: per-class `sp_box_send` arms exist only
for zero-argument methods.

## Change

- `sp_cmp_any` now falls through to `sp_cmp_user(x, y)` instead of raising.
- A generic `sp_cmp_user(x, y)` keeps Ruby's failure (`ArgumentError
  "comparison of X with Y failed"`), and for every top-level user class whose
  `<=>` scope the emitter owns and whose return type is Integer, a specific
  overload is emitted:
  `sp_cmp_user(x : C, y : C)` calls `x <=> y`, raises the same ArgumentError
  when the answer is nil, and narrows to Int32. `sp_cmp_any` is monomorphized,
  so the pair's static types pick the most-specific overload; a common ancestor
  accepts a subclass pair.
- The Comparable include guard no longer refuses a class with subclasses; the
  comparator now covers the heterogeneous sort that guard was protecting
  against.

The `Object` reopen guard and the nil-`<=>` guard stay: Crystal's Comparable
methods compare the spaceship's result directly (a nil/nilable answer does not
compile), and reopening Object would change global dispatch.

## Result

Manifest delta is 18 programs: `test_issue_3188` REFUSED→**PASS**; every other
program in the set keeps its status (11 PASS including all ten baselined PASSes,
1 DIFF unchanged, 4 BUILDFAIL unchanged), except two REFUSED→BUILDFAIL
exposures (`test_call_plan_poly_operator_override`,
`test_issue_3319_comparable_mixed_sort` — the latter needs the boxed-shape array
to be a common-ancestor `Array(Shape)` before the sort can use the helper). No
baselined PASS changed status; no new DIFF. Agent gate green; ledger agree=107
refuse=19 diverge=2.

## Conclusion

Land it. Expected at HEAD: **PASS 1,365**, BUILDFAIL 340, REFUSED 7,347.
