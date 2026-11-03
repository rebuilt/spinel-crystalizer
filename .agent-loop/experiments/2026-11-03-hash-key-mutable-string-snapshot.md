# 2026-11-03 — a mutable String HASH KEY is passed by value (1 REFUSED→PASS)

## Where it came from

Iteration 539's `setbyte` rung exposed `test_hash_key_mutate_rehash` as a build
failure: `expected argument #1 to 'Hash(String, Int64)#[]=' to be String, not
SpStr`. The program's whole point is Ruby's hash-key rule:

```ruby
h = {}
s = "AAA".dup
_miss = (h[s] || 0)   # caches hash("AAA")
s.setbyte(0, 66)      # s -> "BAA"
h[s] = 9
puts(h["BAA"])        # 9
```

## What Ruby does (measured through the program, CRuby is the oracle)

`Hash#[]=` duplicates and freezes a String key, and every lookup compares by
CONTENT — so the stored key is a SNAPSHOT taken at the store, not the mutable
handle. The emitted Crystal hash is `Hash(String, Int64)`, which rejects the
`SpStr` handle outright. Passing `(key).to_s` is therefore exactly Ruby's key,
not a copy that changes the answer.

## Cheapest discriminating experiment

Hand-patched the emitted `.cr` (`h[s]` → `h[s.to_s]`, `h[s] = 9` →
`h[s.to_s] = 9`, the same for `k`) and ran it: it BUILDS, and its stdout/exit
status are byte-identical to `ruby test/hash_key_mutate_rehash.rb` (`diff` empty),
including the later `replace`-then-store section and the cached-hit loop.

## Landed

`cr_str_keyed_hash(TyKind)` names the kinds the emitter spells `Hash(String, V)`
(`TY_STR_INT_HASH`, `TY_STR_STR_HASH`, `TY_STR_POLY_HASH`). At the index READ and
the index STORE sites a key that is a definite `SpStr` (`cr_value_is_spstr`) on
such a hash is emitted as `(key).to_s`; the boxed (`box_key`) spellings are
untouched.

Manifest delta is exactly ONE program (`test_hash_key_mutate_rehash`) — the gate
fire is narrow by construction. Through the corpus harness the target goes
**REFUSED→PASS** and four co-checked programs keep their statuses
(`test_hash_store_boxed_returns` BUILDFAIL, `test_reader_read_only_no_copy` PASS,
`test_setbyte_handle_in_place` PASS, `test_string_ivar_reader_mutators` REFUSED).

## Residual

The same conversion is needed for the other String-keyed hash methods
(`fetch`, `key?`, `delete`, `include?`, `dig`) — none is a corpus gain today, so
they keep their current spelling/refusal rather than take an unmeasured edit.
