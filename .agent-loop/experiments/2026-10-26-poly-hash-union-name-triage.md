# 2026-10-26 — poly-hash stores/merges and the union method-name split (triage)

- Date: 2026-10-26 (driver iteration 22 / loop 63)
- Item(s): the survey's `expected argument #2 to 'Hash(…)#[]='` cluster (8
  programs) and the `undefined method 'each_pair' for Hash(…)` cluster (2).
- Outcome: both are the poly/union boundary, not a local emitter fix. No source
  change; both parked in `BLOCKERS.md` with unblock experiments.

## Cluster 1: a store/merge of a foreign K/V into a concrete hash

`test_hash_store_through_widened_param`:

```ruby
def m(h) = h.store(1, "one")
m({1 => 2}); m({"a" => 3})
```

`test_hash_store_boxed_returns` stores a String value into an Int-valued hash
through a parameter. Ruby mixes K and V types in one Hash; the emitter's boxed
path (`sp_hash_store_any`) is chosen because the receiver is a poly parameter,
but the helper's generic branch is instantiated with the concrete
`Hash(Int64, Int64)` and rejects the String value at compile time. There is no
K/V the emitter can check statically: the parameter is specialized per call
site, and its analyzer type is a poly hash.

The same shape for `merge!`/`update` (3 programs): `def m(h) = h.merge!({"z" =>
:s})` with an Int-valued hash yields `Hash(String, Symbol) can't be merged into
Hash(String, Int64)`.

Measured sub-attempt (reverted): the obvious concrete case is an ivar whose
empty `{}` is later stored with one value class —

```ruby
class Store
  def initialize; @items = {}; end
  def put(item); @items[item.name] = item; end
end
```

— which could be `Hash(String, Item)` instead of the boxed hash. Added
`cr_ivar_concrete_hash` and made the ivar empty-hash pin defer to it; it never
fired: the analyzer types that hash `TY_STR_POLY_HASH` (poly values), not a
concrete kind, because it has no Hash(String, ObjectClass) TyKind. Resolving the
value class needs a first-store AST scan like the one the LOCAL wedge
(`cr_hash_values_mutated` + the store scan) has, which the ivar pin does not.
Reverted; the scan is the unblock experiment recorded in `BLOCKERS.md`.

## Cluster 2: one method name, two Crystal spellings

`test_hash_enum_boxed_cmethod_namesake`:

```ruby
class Req; def each_pair = self; end
def pairs(r) = r.each_pair
p pairs({ a: 1 }).to_a
```

`r` is a poly parameter: for a Hash it must emit `each`, for a `Req` it must
keep `each_pair` (the runtime already emits a `sp_box_send` arm for it). The
rename table keeps the Ruby name on an unknown receiver by design (a rename
would break the user arm) and the Hash instantiation then fails to compile.
`filter`→`select` is the same split when a program also defines `filter`.
Neither is fixable by renaming; the call site needs the boxed dispatch
(`sp_box(recv).sp_send(...)`), which is the `CR_POLY_DISPATCH` rung.

## Next

Take the next non-poly rung from the survey (e.g. `undefined method '[]=' for
String`, a mutable-string store) rather than another rename or hash-store
attempt; both clusters above wait for the P22 boxed-value model.
