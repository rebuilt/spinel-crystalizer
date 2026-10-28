# 2026-10-27 — a Socket constant is refused by name

Item: `test_case_when_builtin_value_const` (`undefined constant
Socket::AF_INET`), the constant-path gap found at iteration 149.

## Measurement

`cr_missing_const` already carries a `Socket` row (Crystal's socket library
spells its family/type constants differently), but the table is not consulted
for a ConstantPathNode emitted from a `when` condition, so the read reached the
emitted program and failed at build time.

## Change

The ConstantPathNode arm refuses a path whose root is `Socket`, by name:
"a Socket constant (Crystal's socket library spells its family and type
constants differently)".

## Result

- `test_case_when_builtin_value_const`: BUILDFAIL → REFUSED (line 9).
- Manifest moves exactly that program (emitted 1,351 → 1,350). Gate green.
- The value-constant-in-`when` equality semantics remain a separate piece.
