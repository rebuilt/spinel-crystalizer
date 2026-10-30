# Hash#values_at and Hash#fetch_values (iteration 280)

## Hypothesis

The frontier queue's named candidate: `Hash#fetch_values` was refused by name
(`crystal's Hash has no fetch_values`), and the three sole-obstacle programs
behind that refusal all also use `Hash#values_at`, which had no arm at all. A
concrete-hash `h.values_at(:a, :c)` emitted Crystal's own `Hash#values_at`,
which answers a **Tuple** (`{1, 3}` on inspect) and **raises KeyError** for a
missing key, where Ruby answers an **Array** and pads `nil`.

## Probe (Crystal 1.21 vs CRuby 4.0.6)

```
Crystal: {a: 1, b: 2}.values_at(:a, :b)  -> {1, 2}            (Tuple)
         {a: 1}.values_at(:a, :zz)       -> KeyError "Missing hash key: :zz"
CRuby:   values_at -> [1, 3]; a missing key -> nil
         fetch_values(:a, :zz) -> KeyError "key not found: :zzz"
         fetch_values with a block -> the block answers a missing key
         fetch_values() -> []; duplicate keys repeat their value
         values_at on a default hash answers the default (probed)
```

A generic helper pair reproduces the Ruby shapes (compiled and run against the
probe):

```
def sp_hash_values_at(h : Hash(K, V), ks : Array(K)) : Array(V?) forall K, V
def sp_hash_fetch_values(h : Hash(K, V), ks : Array(K)) : Array(V) forall K, V
def sp_hash_fetch_values(h, ks, &block : K -> U) : Array(SpValue)   # block form
```

`sp_hash_fetch_values` reuses the existing `sp_hash_fetch`, so the KeyError
carries the missing key and its exact `key not found: <inspect>` message.

## Result

One arm in `cr_emit_call_special` covers both names on a Hash receiver: it
boxes keys for a widened `Hash(SpValue, SpValue)`, refuses a key of another kind
than a concrete hash's (the typed Hash cannot take it; Ruby's miss is nil /
KeyError there), and refuses a default hash (Ruby's `values_at` answers the
default, which the helper cannot see). When every requested key is a literal key
of the receiver's only hash literal, a second non-nilable helper
(`sp_hash_values_at_present`) keeps the element type, so
`values_at(k).each { |v| v << "@" }` binds a concrete `SpStr` instead of
`SpStr?` (the nilable form did not compile).

Measured over all 84 programs mentioning `.values_at(` or `.fetch_values(`:

```
REFUSED -> PASS  test_hash_fetch_keyerror_message
REFUSED -> PASS  test_hash_values_at_appending_block
REFUSED -> PASS  test_hash_values_at_fetch_values
```

No other transition, no PASS lost, no new DIFF/BUILDFAIL. Manifest delta is
exactly those three programs (all NEW-EMIT, previously refused). Expected at
HEAD: **PASS 1,155**, DIFF 57, BUILDFAIL 318, REFUSED 6,407.
