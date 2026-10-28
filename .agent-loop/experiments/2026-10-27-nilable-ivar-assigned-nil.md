# 2026-10-27 — a nilable ivar assigned `nil` outside initialize

Item: `test_case_nilable_int_subject` (`instance variable '@op' of Cpu must be
Int64, not Nil`).

## Measurement

`cr_ivar_assigned_nil` (a write whose value is a bare `nil` ⇒ declare the slot
`T?`) fixes the declaration error — the program then fails on the next seam,
`undefined method '>=' for Nil` at the `case @op` subject: the nilable-ivar
assertion machinery only asserts in RECEIVER positions, not operands/case
subjects. So the nilable declaration is a prerequisite but does not complete the
program; the operand/case-subject assertion is the missing piece (the same
`nilable_locals` gap the `=~` probe exposed at iteration 117).

Reverted; tree clean; fast gate green; counts unchanged (974 / 311 / 6,581).
