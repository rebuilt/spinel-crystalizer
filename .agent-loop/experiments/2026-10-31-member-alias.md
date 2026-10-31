# Iteration 374: `member?` is the include?/key? alias (+1 PASS, +1 refusal)

## Hypothesis

Three BUILDFAILs fail on `undefined method 'member?'`. Ruby's Array#member? is
an exact alias of include?, and Hash#member? of key?/include?; the emitter's
rename table handles `include?` but not the alias.

## Experiments

1. Adding the alias for a CONCRETE hash or array receiver
   (`Hash#member?` → `has_key?`, `Array#member?` → `includes?`) changes exactly
   one program, `test_array_member_empty_var` BUILDFAIL→**PASS**.
2. `test_poly_hash_key_p_kinds` has a union-of-hashes receiver the analyzer calls
   `poly`, and the build error showed the union arms are three Hash types:
   `has_key?` resolves on all of them, but a union may also hold an Array, whose
   arm spells `includes?`; no single name resolves both. That shape is named
   instead (the same rule the `include?` arm already follows for unknown
   receivers).
3. `test_string_range_include_walk` is deliberately NOT covered: Ruby's
   Range#member? on a String range is the `String#upto` walk, not `cover?`, so
   mapping it to Crystal's `includes?` would silently diverge. It stays a
   BUILDFAIL (its `include?` lines have the same walk gap).

## Result

Manifest delta two programs: `test_array_member_empty_var` BUILDFAIL→**PASS**,
`test_poly_hash_key_p_kinds` BUILDFAIL→**REFUSED**. No regression, no new DIFF.

Full gate: `JOBS=12 bash scripts/crystal_agent_gate.sh` → GATE: green.

## Conclusion

`member?` follows the include?/key? translation for concrete container
receivers; a poly receiver is refused by name.

Expected at HEAD: PASS 1,260, DIFF 66, BUILDFAIL 293, REFUSED 6,318.
