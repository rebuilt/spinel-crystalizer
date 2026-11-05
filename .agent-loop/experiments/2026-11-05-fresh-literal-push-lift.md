# A fresh typed array literal pushed a foreign element is lifted to the boxed carrier (1 BUILDFAIL→PASS)

Date: 2026-11-05 (iteration 703).

## Frontier item

STATE item (2), the append residual: the push-shaped fresh-literal forms. The
`20261105-035440` BUILDFAIL survey's `sp_store_any` cluster (2 programs) and
`Array(…#<<` clusters all trace to the same emitter shape.

## Measurement

`p [1, 2].push("x")` emitted `[1_i64, 2_i64].tap { |t| sp_store_any(t, "x") }`.
The store helper has only two overloads — `Array(SpValue)` (boxes) and
`Array(T), x : T` (keeps a concrete element) — so a CONCRETE `Array(Int64)`
receiving a String matches neither and Crystal rejects the call. Ruby widens
the fresh array at run time.

## Implemented

`cr_lit_push_needs_lift` (before `cr_emit_poly_call`) answers: the receiver is a
non-empty `NK_ArrayNode` with no splat element, and the argument has no concrete
spelling or its mapped type is not among the literal's element types. When it
is true the store path emits the literal as the boxed carrier —
`([sp_box(e0), sp_box(e1)] of SpValue)` — so the `Array(SpValue)` overload is
chosen and Ruby's widening happens. The literal's elements are still evaluated
before the arguments, preserving Ruby's left-to-right order.

Same-type pushes (`[1, 2].push(3)`, `["a"].push("b")`) are untouched, which is
what keeps the blast radius to the genuinely widening shapes.

## Result

`test_bundle_int_a` BUILDFAIL→**PASS**, byte-identical to CRuby. Manifest delta:
exactly ONE program. A four-shape probe (`[1,2].push("x")`,
`[1.5,2.5] << "f"`, `[1,2].push(3)`, `["a"].push("b")`) is byte-identical to
CRuby, and the last two emit unchanged.

The append-specific residual stays REFUSED: `[*a].append("s")` (splat literal)
and `("1 2".split << 3)` (a fresh CALL result, not a literal) need the same lift
for a non-literal receiver, and the multi-argument push path
(`[a, 2].push("y", "z")`) is a separate arm. Measured, none of them changes under
this fix, so no exposure is created.

Gate: the full `crystal_agent_gate.sh` at `JOBS=12`.
