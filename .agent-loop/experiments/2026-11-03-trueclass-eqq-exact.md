# 2026-11-03 — `TrueClass === x` / `FalseClass === x` are exact tests (1 DIFF→PASS)

## Item

`test_issue_2966` differed on one line:

```ruby
b = true
f = false
p(TrueClass === f)   # CRuby false, emitted true
```

The emitter maps BOTH `TrueClass` and `FalseClass` to Crystal's `Bool`
(`cr_core_class_name`), so `TrueClass === x` reached Crystal as `Bool === x`,
which is true for either boolean.

## Measured first

`p(TrueClass === b)` (b = true) was already right by coincidence; only the
false operand diverged. Crystal's `Object#==` is defined ACROSS types
(`5 == true` → false, and a `Int64 | Bool | Nil` union compares fine), so
`x == true` / `x == false` is a faithful test for any operand kind.

## Landed

In the `===` arm, before the class table fold:

```c
if (cn is "TrueClass" or "FalseClass" && operand not boxed)
  emit "(<operand> == true)" / "(<operand> == false)"
```

The operand is emitted exactly once, and a nil operand answers false (Ruby's
`===` never raises on nil), matching the arm's existing nil-tolerant rule.

## Measured

Manifest delta is exactly ONE program. Through the corpus harness
`test_issue_2966` goes **DIFF→PASS** (byte-identical to CRuby) and three
co-checked class-test programs keep their verdicts (`case_eq_array_hash_value`
PASS, `issue_3188` PASS, `class_phase2_name_eq` REFUSED).

## Residual

`x.is_a?(TrueClass)` / `instance_of?(TrueClass)` take the same Bool fold in the
is_a? arm; no corpus program uses that shape, so it is left for a measured rung
rather than emitted unmeasured here.
