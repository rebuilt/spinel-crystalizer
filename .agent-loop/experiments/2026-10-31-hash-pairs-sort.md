# Iteration 373: Hash#sort/#min/#max/#sort_by materialize their pairs (+3 PASS)

## Hypothesis

`h.sort` on a Hash is `undefined method 'sort' for Hash` (and `min`/`max`/
`sort_by` likewise). Ruby answers the hash's PAIRS as two-element Arrays —
sorted/compared element-wise — while Crystal's Hash has none of these methods
and enumerates Tuples, which render as `{k, v}` rather than Ruby's `[k, v]`.

## Experiments

1. Probed Crystal with the real shapes: `h.to_a.sort.map { |kv| [kv[0], kv[1]] }`
   prints Ruby's `[[3, 1], [20, 2]]`; `min?`/`max?` on the mapped arrays answer
   the pair (and nil on an empty hash, as Ruby does); `h.to_a.sort_by { |k, v| v }`
   works because a two-parameter block auto-splats a Tuple, and mapping the
   result to Arrays fixes the rendering.
2. The receiver's ANALYZER type is often poly (`h = [{20 => 2, 3 => 1}].first`
   reads `poly_array`), so a `ty_is_hash` arm never fires. The arm therefore also
   follows a LOCAL bound to a constant-index read of an array literal: the
   element at that index IS a hash (the same fresh-literal fact iterations
   364/371 use).

## Result

Three programs change status, all gains, no regression, no new DIFF:
`test_hash_int_int_nested` REFUSED→**PASS**, `test_hash_sort_by`
REFUSED→**PASS** (both were refused by the old Hash#sort arm and now compile),
and `test_issue_2935` BUILDFAIL→**PASS** (all five lines byte-identical to
CRuby).

Full gate: `JOBS=12 bash scripts/crystal_agent_gate.sh` → GATE: green.

## Conclusion

Hash#sort/#min/#max/#sort_by are the hash's pair Arrays, materialized through
`.to_a` and an Array-of-Arrays mapping; `min?`/`max?` keep Ruby's nil answer for
an empty hash.

Expected at HEAD: PASS 1,259, DIFF 66, BUILDFAIL 295, REFUSED 6,317.
