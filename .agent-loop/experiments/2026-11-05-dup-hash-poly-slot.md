# A concrete hash dup'd into a widened poly/value slot gets the boxed carrier
(iteration 736, 2026-11-05)

## Item

STATE frontier #1, value-identity half of the mutable-String VALUE model.
Measured first were the two seams recorded last turn: the ivar
`Hash(String, String)` receiving a `String | SpStr` parameter needs the deep
value model (after widening, the next error is the generic
`sp_hash_store_any` else arm), and the union `[]`/`[]=` on an object-or-int
receiver needs per-kind index dispatch. Neither is a one-turn fix. The
adjacent hash slot-widening shape was bounded.

## Measurement

`test_str_poly_hash_dup_widen`:

```ruby
m = Match.new({ "article_id" => "1", "format" => "html" })
merged = m.path_params.dup     # Hash(String, String)
merged["x"] = 1                # analyzer widens merged to str_poly_hash
puts merged["article_id"]; puts merged["x"]; puts merged.length
```

emitted

```crystal
merged = m.path_params().dup()          # Hash(String, String)
sp_hash_store_any(merged, "x", 1_i64)   # generic else: hh[k] = v
```

The local's slot type is `TY_STR_POLY_HASH` (`Hash(String, SpValue)`) but the
init was spelled with the concrete `Hash(String, String)` the `.dup` answers,
so the store's generic helper could not type-check.

## Experiment

Hand-patched the emitted file with a String-keyed value-boxing copy and a
matching store overload:

```crystal
def sp_str_hash_to_poly(h : Hash(String, V)) : Hash(String, SpValue) forall V
def sp_hash_store_any(h : Hash(String, SpValue), k, v) : SpValue
```

The read/`puts`/`length` surface then agrees with CRuby.

## Change

In the local statement-write arm, a `local = <concrete hash>.dup` whose slot
the analyzer widened to `TY_STR_POLY_HASH` is emitted as
`sp_str_hash_to_poly((<expr>).dup)` (still a copy, so it does not alias the
source). The two helpers are emitted only behind `uses_str_hash_to_poly`, so
no other program's text changes; the fully boxed `TY_POLY_POLY_HASH` twin was
already handled by the same arm. The generic `sp_hash_store_any` stays
untouched (it is in the unconditional prelude); the new overload is the more
specific one.

## Result

Manifest delta exactly 2 programs, both gains, byte-identical to CRuby:
`test_str_poly_hash_dup_widen` and `test_str_poly_hash_dup_widen_from_int`
BUILDFAIL→**PASS**. No PASS regression, no new DIFF. Gate green (manifest PASS,
inventory PASS at 32 rows with the stale `display` row, ledger agree=108
refuse=19 diverge=2). Counts at HEAD expected: **PASS 1,637 / DIFF 31 /
EXITDIFF 2 / BUILDFAIL 260 / REFUSED 7,229**.
