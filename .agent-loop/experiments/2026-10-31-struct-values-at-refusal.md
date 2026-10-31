# Iteration 372: Struct#values_at is refused by name (1 BUILDFAIL→REFUSED)

## Hypothesis

`test_struct_values_at_float_offset` calls `s.values_at(...)` with Float
offsets, Ranges and non-integers. Ruby's Struct#values_at truncates a Float
toward zero (`-0.5` → 0, `-1.5` → -1), expands a Range, and raises with exact
texts (`offset 3 too large for struct(size:3)`,
`no implicit conversion of String into Integer`). The synthesized Crystal struct
class has no such method, and Crystal's argument model cannot even take a Float
index, so the call shipped as a build error.

## Experiments

1. Probed CRuby for the whole surface: `s.values_at(0.5)` → `[1]`, `(-0.5)` →
   `[1]`, `(-1.5)` → `[3]`, `(3.0)` → IndexError "offset 3 too large for
   struct(size:3)", `(-4.0)` → "offset -4 too small for struct(size:3)",
   `String`/`Symbol` → TypeError, Range → expanded, no args → `[]`.
2. A first attempt at a broader refusal (String bang mutators on untracked
   receivers) was measured and **reverted**: it changed 11 programs, 7 of them
   baselined PASSes whose receivers ARE emitted as SpStr (the tracking is not
   visible to the predicate the arm used), so it would have regressed them.

## Result

The call is refused by name with the surface it would need. Manifest delta is
exactly one program: `test_struct_values_at_float_offset` BUILDFAIL→**REFUSED**.
No PASS change, no regression, no new DIFF.

Full gate: `JOBS=12 bash scripts/crystal_agent_gate.sh` → GATE: green.

## Conclusion

A struct member-index surface that is not modeled is named instead of shipped as
a build error. Expected at HEAD: PASS 1,256, DIFF 66, BUILDFAIL 296,
REFUSED 6,319.
