# 2026-10-29 — the widened-hash merge refusal (3 BUILDFAIL→REFUSED); `sp_arr_delete` yields its object

## `merge!`/`update` into a widened hash

`test_merge_poly_hash_through_param`, `test_polypoly_hash_update` and
`test_rindex_regexp_polypoly_merge` emit e.g.

```crystal
h.merge!({ "x" => 2_i64, 3_i64 => :z })   # h : Hash(String | Symbol, Int64 | String)
```

Ruby widens a Hash on merge; Crystal's `Hash(K, V)` is invariant, so a literal
whose key/value kinds differ from the receiver's inferred union cannot type
check. The refusal fires for a *widened* hash (a poly-hash parameter, or any
receiver the analyzer typed `TY_POLY_POLY_HASH`) merged with a **non-empty hash
literal**. The empty-literal case keeps its working `sp_merge_empty` path, and a
block-form `update` is untouched.

Measured over all 60 programs using `merge!`/`update`: exactly the three above
turn BUILDFAIL→REFUSED, no PASS changes. A first cut keyed only on
poly-hash *parameters* and converted just one of the three (the other two widen
a local).

## `sp_arr_delete` must yield its object

Ruby's `Array#delete(obj) { |v| ... }` yields `obj` when the element is not
found; the helper ended `found ? last : yield` with no argument, so a block with
a parameter failed to build. `yield obj` is the correct form (a zero-arity
block still compiles). At HEAD this changes no status — the one program it
aims at (`test_array_delete_block_float_past_int`) is already a named refusal
at its array-gap store since iteration 227 — it is a correctness fix that
retires the "too many block parameters" cluster.

Manifest: 3 NOW-REFUSED + 2 CHANGED (`test_str_array_delete_boxed_needle`,
`test_array_fold_delete_flatten_rindex`, status unchanged).

Expected adopted-relative: **PASS 1,099**, DIFF 69, BUILDFAIL 342, REFUSED
6,427.
