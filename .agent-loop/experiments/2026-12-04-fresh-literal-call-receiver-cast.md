# A local's mixed-literal element read in call-receiver position casts every literal kind

## Item

`test_poly_aref_class_method_not_held` (BUILDFAIL) stops on
`p rows[2][1, 2]` with `rows = [[10, 20, 30], {"a" => 1}, "abc"]`:

```
Error: wrong number of arguments for 'Hash(String, Int64)#[]' (given 2, expected 1)
```

The emitter casts `rows[0]` (`.as(Array(Int64))`) and `rows[1]`
(`.as(Hash(String, Int64))`), but leaves `rows[2]` as the literal's element
union (`Object | String | Int64`), so Crystal dispatches `[]` on the Hash
member.

`cr_fresh_literal_elem_ty`'s `from_local` gate allowed a non-object element
only when the selected element was an `ArrayNode` AND the read was a call's
receiver.

## Hypothesis

Extending that call-receiver allowance to every non-object element kind makes
`rows[2]` `.as(String)` and the program byte-identical to CRuby.

## Probe

Hand-patched emitted `.cr`:

```crystal
p(rows[2_i64].as(String).not_nil![1_i64, 2_i64])
```

builds and its stdout is byte-identical to CRuby (7 lines). So the item is one
BUILDFAIL→PASS.

## First implementation (broad) and the measured trap

The first version allowed `NK_CallNode` parent for every element kind. The
manifest delta was 14 programs, and the corpus subset showed a **PASS
regression**: `test_boxed_nil_string_identity` (baselined PASS) failed with

```
In test_boxed_nil_string_identity.cr:1868:3
  p(arr[0_i64]?.as(String).nil?())
Error: can't cast (Int64 | Nil) to String
```

Its `arr = [defined?(nope), 1]`: the element `defined?(nope)` is typed String by
the analyzer but EMITS nil, so the analyzer kind is not the emitted type.

## Landed implementation (narrow)

`cr_elem_literal_node` accepts the node kinds whose emitted Crystal value is
exactly the analyzer kind (`StringNode`, `IntegerNode`, `FloatNode`,
`SymbolNode`, `ArrayNode`, `HashNode`, `RangeNode`, `NilNode`, `TrueNode`,
`FalseNode`). The call-receiver exemption now requires both a `NK_CallNode`
parent and such a literal element. The `argpos`/`hash_local`/object arms, the
SpStr exclusion and the selected-Array `combination`/`permutation` exclusion are
unchanged.

`test_poly_aref_class_method_not_held` emits
`rows[2_i64].as(String).not_nil![1_i64, 2_i64]` and is byte-identical to CRuby;
`test_boxed_nil_string_identity` returns to its old spelling.

## Measurement

Manifest delta is 11 programs. All 11 were built and compared through
`scripts/crystal_corpus.sh`:

```
PASS  test_boxed_endless_float_step
PASS  test_boxed_string_to_i_cruby
PASS  test_casecmp_p_fold
PASS  test_issue_2934
PASS  test_poly_aref_class_method_not_held      (BUILDFAIL -> PASS)
PASS  test_poly_class_dispatch
PASS  test_poly_to_i_base
PASS  test_poly_user_relop_no_coerce
PASS  test_route_object_ivar
PASS  test_safe_nav_poly_dispatch               (n266's gain, confirmed)
PASS  test_spaceship_incomparable_nil
```

10 held PASS, the target is the only transition, **0 PASS regressions**, 0 new
DIFF. Canaries: `test_boxed_range_iterators`, `test_poly_walk_array_kinds`,
`test_user_join_on_block_param` and
`test_exception_accessor_dispatch_same_name` hold PASS;
`test_combination_each_spread_value` holds its baselined BUILDFAIL (the handoff
called it a PASS canary, but `test/crystal_corpus_baseline.txt` records
BUILDFAIL and its emission is unchanged).

Gate: `scripts/crystal_agent_gate.sh` green (agree=177).

## Counts

HEAD expects **2,676 PASS / DIFF 38 / EXITDIFF 2 / BUILDFAIL 136 / REFUSED
6,307** (2,852 emitted of 9,159). No inventory row changes: the target is a
BUILDFAIL→PASS and there is no new DIFF; the two stale `fixable` rows and
n265's owed `test_integer_conversion_of_nilable` row stay owed to the next
adoption.
