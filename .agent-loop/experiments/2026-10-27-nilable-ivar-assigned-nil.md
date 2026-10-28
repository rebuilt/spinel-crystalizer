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

## Correction (iteration 148)

The "operand/case-subject assertion" is NOT the right fix for the case subject:
`case nil` is legal Ruby (it dispatches on `NilClass#===`), so asserting
`.not_nil!` would turn a legitimate else-arm into a NilAssertionError. The
`case_nilable_int_subject` program needs the subject to stay nilable through the
comparison — a nilable case subject (Crystal's `when 0..4` on an `Int64?` does not
compile), which is a representation question, not an assertion.

The operand half (`cr_emit_operand_nn`) is already applied to binop operands; the
remaining `… for Nil` programs split into (a) nilable case subjects and (b)
nilable receivers in poly paths — both parked.

## Side finding (iteration 149): constant paths in `when` bypass the refusal table

`test_case_when_builtin_value_const` fails with `undefined constant
Socket::AF_INET`. `cr_missing_const` already carries a `Socket` row (Crystal's
socket library spells its family constants differently), but that table is not
consulted for a ConstantPathNode emitted from a `when` condition, so the read
reaches the emitted program and fails at build time instead of being refused by
name. Adding `Socket::*` to the refusal path for constant reads would turn it
into a named refusal (not a PASS); the value-constant-in-`when` semantics
(equality, not `Module#===`) are a separate, larger piece.
