# A subjectless `case` tests its when conditions for Ruby truthiness (1 REFUSED→PASS)

Date: 2026-11-05 (iteration 705).

## Frontier item

The `SplatNode` sole-obstacle bucket: `subjectless_when_truthiness`, whose only
refused construct was `case; when *l2 …`. Measuring the rest of the program
showed a second, hidden gap: the emitter spelled a SUBJECTLESS case as
`case nil when <cond>`, and Crystal's `===` answers false for a true condition
(`true === nil`), so the earlier lines (`when Object`, `when 0`, `when []`) would
have diverged too. The program was refused before reaching them.

## Implemented

`cr_emit_case`: when the case has no predicate, emit an if/elsif chain — Ruby
tests each when condition for TRUTHINESS in source order, and a when with
several conditions is their `or`. Three condition shapes:
* a statically truthy/falsy literal folds (`cr_lit_truthiness`: `0`, `""`, a
  Symbol are truthy); an EMPTY array/hash literal folds to `true` (it is truthy
  and has no Crystal type to name);
* a splat condition spreads its array and takes the arm when ANY item is
  truthy (`(expr).any? { |w| sp_truthy(w) }`);
* anything else goes through `sp_truthy`.
`sp_truthy` (gated on the new `uses_truthy_pred` flag) has three overloads:
`Bool` answers itself, `Nil` answers false, and every other Object answers true
— Crystal's overload resolution dispatches a union at run time.

## Result

`subjectless_when_truthiness` REFUSED→**PASS**, byte-identical to CRuby (all six
lines, including `when *[nil, 0]` → `:hit`). Manifest delta: exactly ONE program
(`NEW-EMIT`); no other corpus program's emission changed, no new DIFF, no
exposure. `value_leaves_logic` (BUILDFAIL) and `nested_while_shared_header`
(DIFF) are unchanged — their blockers are the unrelated `<<`/`__enum_` seams.

Gate: the full `crystal_agent_gate.sh` at `JOBS=12`.
