# A hash's values are mutable only when the block mutates THEM (iteration 734,
2026-11-05)

## Item

STATE frontier #1, the mutable-String VALUE model: the `Hash#each` value
cluster (`test_hash_each_store_beside_appending_aset`,
`test_hash_each_value_into_mutable_string_param`, ...).

## Measurement

`test_hash_each_store_beside_appending_aset` emitted

```crystal
source = { "field" => SpStr.wrap("Ada") }   # Hash(String, SpStr)
target = HashFactory.build()                # Hash(String, String)
target[key] = value                         # value : SpStr
```

`cr_hash_values_mutated` returned true for `source` because its `each` block
contains a call named `[]=` — the store into ANOTHER hash — and `[]`/`[]=` are
both in `cr_spstr_mutator`'s list. The mutation predicate never asked what the
call is called ON.

## Change

`cr_hash_values_mutated` now finds the block's VALUE parameter (`each` /
`each_pair` value = requireds[1], `each_value`/`values` = requireds[0]) and
only counts a mutator call whose RECEIVER is a read of that parameter. A
`[]=`/`[]` on another receiver is not a mutation of this hash's values
(iteration 714 measured the same correction as corpus-neutral; it is the
correct predicate and the prerequisite for the value-identity work).

## Result

Manifest delta 7 programs (`test_bundle_poly`, `test_hash_each_entry_literal`,
`test_hash_each_key_value`, `test_hash_each_store_beside_appending_aset`,
`test_hash_value_poly_appending_writer`, `test_issue_3227_container`,
`test_string_hash_value_block_append`), re-ran in full: 6 PASS held, 1 kept its
BUILDFAIL — **no status transition, no PASS regression, no new DIFF**. The
target's next seam is the union `[]`/`[]=` on `(Int64 | OtherContainer)`
(`boxed = [OtherContainer.new, 1].first`); program 2's next seam is an ivar
`Hash(String, String)` storing a `String | SpStr` parameter, the identity half
of the VALUE model.

Gate green (manifest PASS, inventory PASS at 32 rows with the one stale
`display` row, ledger agree=108 refuse=19 diverge=2). Counts unchanged:
**PASS 1,634 / DIFF 31 / EXITDIFF 2 / BUILDFAIL 263 / REFUSED 7,229**.
