# 2026-10-26 — refusing a poly-hash store whose literal family differs

- Date: 2026-10-26 (driver iteration 8 / loop 49)
- Item: the poly-hash `Hash(…)#[]=` cluster; iteration 48 established that the
  store's analyzer kind is already `TY_POLY_POLY_HASH`, so the literal's family
  had to be read from the local's declaration.
- Hypothesis: a declaration-family scan can refuse the shapes Crystal cannot
  represent, converting build errors into named refusals.

## Change

Two helpers plus one gate in the poly-store arm:

- `cr_local_hash_literal` returns the `HashNode` a local is bound to when that
  is its **only** write in the scope.
- `cr_hash_literal_families` classifies the assoc keys/values as int / float /
  string / symbol when uniform (0 otherwise).
- The poly-store arm refuses `h[k] = v` when the key or value family differs
  from the literal's and `cr_recv_pin_kind != 2` (a pre-pass-boxed
  `Hash(SpValue, SpValue)` takes the runtime helper fine).

Reasons are named at the Ruby line: "a hash store whose key type differs from
the hash literal's …" / "… value type differs … (a widened value needs the boxed
Hash(SpValue, SpValue))".

## Result

```
test_hash_mixed_key_writes  BUILDFAIL -> REFUSED   (8 stores)
test_hash_poly_value_local  BUILDFAIL -> REFUSED   (2 stores)
```

Manifest changed for exactly those two programs (1,345 -> 1,343 emitted,
6,594 -> 6,596 refused). No PASS can move: both were BUILDFAIL.

## Still open

`test_hash_store_boxed_returns` stores through a poly value read
(`[r0, 1][ARGV.size]`) and a parameter, so the local-literal scan does not see
it; it stays BUILDFAIL. The representation fix (box the local from its mixed
store, emit `Hash(SpValue, SpValue)` at the literal) is the P22 poly-hash rung.
