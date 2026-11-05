# `Hash#[]=` cluster and the mutable-value scan, re-measured (no source change)

Date: 2026-11-05 (iteration 714).

Three candidate fixes for the survey's largest `Hash(…)#[]=` cluster were
implemented and measured; none gained a PASS without a regression, so all were
reverted.

## 1. `cr_hash_values_mutated`: container ops counted as String mutations

`cr_hash_values_mutated` marked a hash's values as mutable Strings if ANY call
in its `each`-block was a `cr_spstr_mutator`, and that list contains `[]`/`[]=`.
So `source.each { |k, v| target[k] = v }` (a store into ANOTHER hash) marked
`source`'s values mutable, emitting `{ "field" => SpStr.wrap("Ada") }`; the
store then failed with `Hash(String, String)#[]=` vs SpStr.
Narrowing the scan to mutators whose RECEIVER is one of the block's parameters
(first version read the block params from the wrong node — for a
`BlockParametersNode` they are nested under `parameters.requireds` — and
reverted two PASSes; the corrected version was clean) is a correct change but
**corpus-neutral**: 7 programs re-emit, no status moves. The target program then
fails at its NEXT seam (`undefined method '[]' for Int64 (Int64 | OtherContainer)`
— union dispatch). Excluding `[]`/`[]=` only was also neutral (4 programs).

## 2. Widen a non-empty hash literal from a later `[]=` store

A local bound to a non-empty hash literal whose later `[]=` stores a foreign
key/value kind (`options = {dirs: []}` then `options[:name] = v`) must widen to
the boxed carrier. Implemented a scan (`cr_hash_literal_store_widens`, mirroring
the constant helper) plus `cr_mark_hash_box` + a `poly_hashes` pin. Measured
over 12 programs: NO PASS gain, and THREE programs moved to DIFF
(`test_hash_poly_value_local` REFUSED→DIFF,
`test_string_hash_alias_block_param_store` and
`test_string_hash_key_block_param_store` BUILDFAIL→DIFF) — each then fails on
mutable-String identity (`options[:dirs] << "x"` must be visible through the hash,
so the stored value must be an SpStr handle, not a copy). That is the
mutable-String value-model rung, so the widening cannot land first.

## 3. `test_range_local_passed_to_call`

`mixed[0]..mixed[1]` over a heterogeneous array has union ends, and Crystal's
`Range#each` expands a macro that calls `current < end_value` — a union end is
not comparable. Ruby makes a String Range here; the emitter would need a
run-time range-kind dispatch (the union-value model). Not bounded.

## Next bounded candidates

The `Hash#[]=` cluster needs the mutable-String VALUE model (stored values as
SpStr handles, shared with the caller) before any of its widenings can land —
recorded here. Independent candidates remain: a fresh builtin-array receiver's
widening (`String#bytes`), the re-iterable enumerator value, the bound-method
VALUE model, and the METHOD-VERSION family.

Gate: green at HEAD with no source change.
