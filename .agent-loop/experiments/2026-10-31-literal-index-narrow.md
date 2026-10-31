# Iteration 371: a mixed array literal's constant-index read is narrowed (+3 PASS)

## Hypothesis

Iteration 364 narrowed a constant-index read of a CALL that returns a fresh
mixed array literal (`def two = ["a", 7]; two[0]`). An array LITERAL receiver is
the same case, only one step shorter: `[s, 0][0]` creates the array and reads it
immediately, so the element's kind is exactly the literal's. The emitter already
knew the mixed-literal read was a union (`cr_value_emitted_union`) but only used
that to choose the union dispatch, never to narrow the element.

## Experiment

Extending `cr_fresh_literal_elem_ty` with an `ArrayNode` receiver (the same
homogeneous/mixed and in-range checks, `.as(T)` at the read) changes 19
programs. A targeted corpus run over exactly those 19 gives **three
BUILDFAIL→PASS and zero regressions**:
`test_each_codepoint_with_index_boxed`, `test_string_index_negative_start`,
`test_string_rpartition_empty_separator`. The other sixteen are unchanged
(10 PASS held, 9 still BUILDFAIL on their own next seams).

## Result

Manifest delta is 19 programs, all mixed-literal constant-index reads. No
regression, no new DIFF.

Full gate: `JOBS=12 bash scripts/crystal_agent_gate.sh` → GATE: green.

## Conclusion

A constant-index read of an array literal — the fresh-array producer closest to
the read — is narrowed to the literal's element type, the same rule iteration
364 applied to a call returning that literal.

Expected at HEAD: PASS 1,256, DIFF 66, BUILDFAIL 297, REFUSED 6,318.
