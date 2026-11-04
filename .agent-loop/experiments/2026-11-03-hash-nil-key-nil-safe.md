# 2026-11-03 (27) — a read used as a key of a widened hash is nil-safe (1 DIFF→PASS)

## The row

`test/hash_nil_key_program_last_print` (issue #4134's follow-up):

```ruby
b = [5, 6][ARGV.size + 7]   # nil
seen = {}
seen[3] = 0
seen[b] = 1                 # a nil KEY is legal
p seen                      # {3 => 0, nil => 1}
```

The emitted program died on the first line with `Index out of bounds`: `b` was
declared `Int64`, because its only read — the key of `seen[b] = 1` — was not on
the nil-use list, so `cr_all_reads_nil_safe` said no and `b = [5,6][…]` kept the
raising read.

## Measurement

`seen = {}` is emitted `Hash(SpValue, SpValue).new` and the store goes through
`sp_hash_store_any(seen, b, 1)`; the AST node the nil-use scan sees is still the
`[]=` CallNode. The emitter's boxed-hash pin (`cr_recv_pin_kind == 2`) is
registered at EMISSION time for an empty literal, so it is not visible to the
pre-pass; the analyzer type `TY_POLY_POLY_HASH` is, and answers for exactly the
same carrier (`sp_box`ing the key accepts nil).

## Change

In the nil-use scan's call branch: a read that is the KEY argument of a `[]=`
whose receiver is `cr_recv_pin_kind == 2` OR typed `TY_POLY_POLY_HASH` counts as
nil-safe. A concrete `Hash(Int64, V)` is untouched (a nil key would not
typecheck, and Ruby's answer there is the emitter's existing refusal).

## Result

`test_hash_nil_key_program_last_print` is byte-identical to CRuby
(`b : Int64? = [5_i64, 6_i64][ARGV.size() + 7_i64]?`). The manifest delta is
exactly that one program, so the one-program subset run is the whole regression
surface; it PASSes. The sibling `test_hash_nil_key_local_copy` still differs (its
key arrives through a local copy) and `test_or_default_never_nil` still needs a
nil-extension WRITE and a nil-safe `||` right operand.

Counts at HEAD: PASS **1,524** expected, DIFF 50, BUILDFAIL 307. Owed at the next
adoption: REMOVE the `test_hash_nil_key_program_last_print` row.
