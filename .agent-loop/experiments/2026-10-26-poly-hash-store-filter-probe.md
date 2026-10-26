# 2026-10-26 — poly-hash store and `filter` probes (both need the next seam)

- Date: 2026-10-26 (driver iteration 7 / loop 48)
- Survey clusters: `Hash(…)#[]=` key/value mismatch (6 BUILDFAILs) and
  `undefined method 'filter'` (2 BUILDFAILs).
- Both were probed and neither lands alone.

## Poly-hash store

The emitted store is `sp_hash_store_any(h, k, v)` from the poly-hash arm
(`poly_store`), and the build error is inside the helper's generic
`else hh[k] = v` branch. Instrumenting the store arm shows the receiver's
analyzer kind is already **`TY_POLY_POLY_HASH`** for every mixed store:

```
h1 = { :a => 1 }; h1["x"] = 9        hk=30 kt=STRING
h2 = { "a" => 1 }; h2[:b] = 2        hk=30 kt=SYMBOL
h3 = { 1 => 2 };   h3[:x] = 3        hk=30 kt=SYMBOL
```

The store widened the local's kind, so the declaration's key/value family is
not visible here and a key-family mismatch test cannot fire. A refusal (or a
widening) needs to read the local's **first write** (the hash literal's key/value
node kinds) and check `cr_recv_pin_kind != 2` (a pre-pass-boxed
`Hash(SpValue,SpValue)` takes the helper fine). That is the unblock; the
representation fix is the P22 poly-hash rung.

## `filter`

Ruby's Enumerable#filter is select; a `filter → select` rename in
`cr_translate_name` is correct but does not by itself move the two programs:

- `test_issue_2930` then fails with "too many block parameters (given 2,
  expected maximum 1)" on `row.reject { |a, b| ... }` over a poly array of pairs;
- `test_poly_blockless_map_enum` then fails with "'Array(Int64)#map' is expected
  to be invoked with a block" (a blockless map on a poly receiver).

Both next errors are the poly-container/tuple seams, so the rename was reverted
rather than shipped as emission churn with no status change. It should be part of
the batch that lands those seams.
