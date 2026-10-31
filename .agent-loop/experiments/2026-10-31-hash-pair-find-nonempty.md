# Iteration 378: Hash#min_by/#max_by over a provably non-empty hash (+1 REFUSED→PASS)

## Hypothesis

Iteration 377 measured that routing the analyzer's synthesized
`__enum_min_by__N` / `__enum_max_by__N` helper to
`(h).to_a.min_by(?) { |k, v| … }.try { |kv| [kv[0], kv[1]] }` made three
programs worse, because the `.try` answer is nilable and a caller's `pair[0]`
cannot compile. The missing fact is that the receiver never answers nil: a
non-empty hash always yields a pair for min_by/max_by.

## Experiment

The arm is taken only when the helper's receiver provably never answers nil:

- a NON-EMPTY hash literal argument, or
- a PARAMETER whose every call site (resolved to the same scope) passes a
  non-empty hash literal — a new `cr_all_calls_nonempty_hash` scan (a call we
  cannot resolve, or that passes anything else, keeps the refusal).

`min_by`/`max_by` then use the non-`?` Crystal form and `.not_nil!` (exact: a
non-empty receiver always answers); `find`/`detect` keep the `.try` form, since
"nothing matched" is a real nil that Ruby also answers. The `?` forms are not
used, so an empty receiver can never reach the raising path.

## Result

Manifest delta is one program: `test_hash_min_max_find` REFUSED→**PASS**
(byte-identical to CRuby on all ten lines: min/max by value, by String value, by
`v.length`, by Integer key, plus `find`/`detect` including the no-match nil and
the `pair[0]`/`pair[1]` reads). The other two programs of the family stay
REFUSED (their receivers are not provably non-empty). No regression, no new
DIFF.

Full gate: `JOBS=12 bash scripts/crystal_agent_gate.sh` → GATE: green.

## Conclusion

A whole-program "every call site passes a non-empty hash" fact turns the
pair-find materialization from harmful to exact for min_by/max_by.

Expected at HEAD: PASS 1,261, DIFF 66, BUILDFAIL 292, REFUSED 6,318.
