# 2026-10-28 — typed-hash stores of a foreign kind are now refused by name

## Why not the parameter widening (the item STATE named)

STATE's next item was the poly *parameter* widening behind
`test_array_transpose_nil`. Reading the emitted program showed the parameter is
emitted **unannotated** (`def transpose_ints(a)`), so Crystal infers it from the
call sites (`Array(Int64)`, `Nil`, `Array(SpValue)`), while the analyzer calls it
poly and the call site emits `sp_send_any(a, "transpose")`. Making that compile
needs the parameter boxed and every call site boxing — and then every use inside
the body unboxing (`a.transpose` on a boxed value has no per-class arm at all,
since only user classes get `sp_box_send` arms). That is the whole poly-boundary
representation, not a turn-sized change; the program's own semantics (`[1].
transpose` raises TypeError, `[]` answers `[]`) would then need the container
arm too. Left parked with that reasoning.

## What was landed instead

The typed-hash store family (`expected argument #N to 'Hash(K, V)#[]=' to be
…`) was the biggest remaining coherent cluster. Ruby widens a hash on a foreign
key or value (`{:a => 1}["b"] = 2`), while the emitted `Hash(K, V)` cannot hold
the pair, so Crystal rejects the call outright. The emitter now names the shape
at the Ruby line instead:

```
a Hash store whose key or value kind differs from the receiver's typed Hash
(Ruby widens the hash; Crystal's Hash(K, V) rejects the pair)
```

The predicate (`cr_hash_store_mismatch`) is deliberately narrow: it only claims
the four fully-typed kinds (`Hash(String|Int, String|Int)`), only when the
receiver is not a pinned/boxed carrier and not a poly hash parameter (those go
through `sp_hash_store_any`), and it accepts a String-ish key/value for a
String side so a mutable-slot read is not refused.

## Measured

320-program BUILDFAIL list: **8 PASS / 0 DIFF / 7 REFUSED / 305 BUILDFAIL**
(one BUILDFAIL→REFUSED: `test_hash_str_value_poly_coerce`).

Regression check: the 87 baselined-PASS programs that contain an index store
(`grep -lE '\] *=[^=]'` over the PASS key set, keys mapped `test_X` →
`test/X.rb`) were re-run — **all 87 PASS**. A store that compiles today cannot
be claimed by the predicate: its kinds match, or its carrier is pinned/boxed, or
the hash kind is a `*_POLY_HASH`.

Manifest diff: exactly 1 program.

Expected adopted-relative counts: **PASS 1,020**, DIFF 71, BUILDFAIL 316,
REFUSED 6,537.

## Note for the next item

The other hash-store failures have different roots: `Hash(Symbol,
Array(SpValue))#[]=` given a String is a *declaration* problem (the value side
should be `SpValue`, not `Array(SpValue)`), and the `Array(Int64)#[]=` cases are
the same container widening. Both need the emitted-container fact.
