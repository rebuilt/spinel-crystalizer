# Iteration 364: a fresh mixed-literal tuple read is narrowed (+1 BUILDFAIL→PASS)

## Hypothesis

`def two = ["a", 7]` returns Crystal's `Array(Int64 | String)`, so every read
of it is the element union: `two[0].upcase` is `undefined method 'upcase' for
Int64 (compile-time type is (Int64 | String))`, and `@v = two[0]` cannot be
stored into the `String?` slot the analyzer derived. In Ruby the answer is the
element AT that index, and for a method whose body is a single array literal the
array is created by the call and read immediately — no write can intervene — so
the element's kind is exact.

## Experiments

1. Probe (`/tmp/exp/it5/q.rb`): `def two = ["a", 7]; p two[0].upcase` and
   `x = two[1]; p x + 1` both failed to build on the element union; CRuby prints
   `"A"` and `8`.
2. Narrowing to `.as(String)` / `.as(Int64)` at the read makes the probe build
   and print CRuby's answers exactly.
3. `test_tuple_elem_local` additionally reads `trip()[1]` through the nilable
   `[]?` form (the local's nil-use tally registers it): `s : Symbol? =
   trip()[1_i64]?` then failed with `type must be (Symbol | Nil), not (Bool |
   Float64 | P | Symbol | Nil)`. Since the index is proven in range on a fresh
   literal, the `[]?` form can only answer the element, so the cast applies to
   it too and the whole program becomes byte-identical to CRuby.

## Result

The rule fires only for a bare/self call with no arguments whose callee body is
a single ArrayNode literal, at a constant index (negative counted from the end)
inside range, with a mixed literal and a concrete scalar element. Manifest delta
is exactly one program: `test_tuple_elem_local` BUILDFAIL→**PASS**, byte-identical
to CRuby on all 20 lines. A local or constant receiver is deliberately NOT
covered: a callee could mutate that array between its creation and the read, so
the element kind would not be proven. No regressions, no new DIFF.

Full gate: `JOBS=12 bash scripts/crystal_agent_gate.sh` → GATE: green.

## Conclusion

A constant-index read of a call returning a fresh mixed array literal is
narrowed to the literal's element type. Expected at HEAD: PASS 1,251, DIFF 66,
BUILDFAIL 306, REFUSED 6,314.
