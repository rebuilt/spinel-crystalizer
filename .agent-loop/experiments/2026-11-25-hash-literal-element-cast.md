# 2026-11-25 — a HASH literal element selected through a local (iteration 82, n110)

## The question

`test/poly_str_hash_keys_boxed.rb` is BUILDFAIL with
`no overload matches 'sp_store_any' with types Array(Int64), String`. Its
emitted body (HEAD, `/tmp/opencode/exp/n112/k.cr`):

```crystal
hs = [{ "a" => 1_i64, "b" => 2_i64 }, { "x" => "y" }, { "m" => 1_i64, "n" => "two", "o" => nil }, Hash(SpValue, SpValue).new, { 1_i64 => 2_i64 }]
h = hs[2_i64]
ks = h.keys()
ks.tap { |__spz1| sp_store_any(__spz1, "zz");  }   # <- no overload
ks[0_i64] = "changed"
```

Hypothesis A (from the handoff): the rung is three pieces — lift a `keys`
answer into the boxed carrier, keep `sp_store_any` matching, and route the index
store through a store helper.

Hypothesis B (cheaper): the local `h` carries the CRYSTAL UNION of all five
hashes only because the mixed-literal element cast refuses a hash element read
through a local. Give `h` its own hash type and every downstream line types
itself: `ks` is `Array(String)`, `sp_store_any`'s `Array(T), x : T` overload
matches, and `ks[0] = "changed"` is Crystal's own.

## The discriminating probe

Hand-patched `k.cr` with one character-level edit (`p.cr`):

```
- h = hs[2_i64]
+ h = hs[2_i64].as(Hash(String, Int64 | String | Nil))
```

(first attempt spelled `Int32` from the analyzer's spelling habit; Crystal
infers `Int64` for the literal `1_i64`, and the cast then refused the union.)

`crystal build --release` succeeds; the binary is BYTE-IDENTICAL to the local
CRuby 4.0.9 over all eight printed lines. Hypothesis B holds — one piece, not
three. `sp_boxed_arr` is not even emitted in this program (`uses_widen_boxed`
unset), so hypothesis A's carrier would have needed a helper, a binding site and
a new index-store helper (`sp_store_insert_any` in the prelude is dead code and
spells Ruby's `insert`, not `[]=`).

## Why the arm was gated off, and what re-opens it safely

`cr_fresh_literal_elem_ty` blocks a `from_local` read whose element is not a
user object unless the read is immediately a call receiver or an argument whose
array is only ever indexed. The hazard is the element being REPLACED at run
time: `cr_local_literal_array` already rejects the literal's local for every
direct mutator (`[]=`, `<<`, `push`, `insert`, `delete_at`, `map!`, …, which is
also how the analyzer lowers an index store), but the element could still be
swapped through an ALIAS — `a = hs`, `f(hs)` storing into its parameter, or a
returned array. That is why the pre-existing arms restrict by position.

So the new arm adds `cr_local_never_escapes(g, recv)`: every read of the array
local has a parent that is not an `ArgumentsNode`, `SplatNode`,
`BlockArgumentNode`, any write node, or a `ReturnNode`. A receiver read
(`hs.each`) and an indexed read (`hs[2]`) are allowed; in the target `hs` is
only ever the receiver of `each` and the receiver of `[2]`.

The type itself is spelled by a new `cr_lit_hash_union_ty`: `Hash(<key union>,
<value union>)` over the simple literal kinds (Integer/Float/String/Symbol/
nil/true/false), each key and value also required to agree with the analyzer's
own kind so a mutable-`SpStr` string literal (TY_STRBUF) or a Bignum is left
alone. This mirrors exactly what Crystal infers from the same literal, so the
cast states the literal's own type. It is used ONLY on the new arm (a
`from_local` hash element), so the inline arms keep the narrower
`cr_lit_hash_ty` spelling.

## Measurement

Manifest delta exactly 5 programs (`test_method_object_poly_builtin_receiver`,
`test_nil_hash_param_boxed_as_nil`, `test_object_array_walk_param`,
`test_poly_str_hash_keys_boxed`, `test_poly_struct_long_class_name_aset`); all
five re-run through the corpus harness:

| program | baseline | now |
|---|---|---|
| test_poly_str_hash_keys_boxed | BUILDFAIL | **PASS** (byte-identical) |
| test_nil_hash_param_boxed_as_nil | PASS | PASS |
| test_poly_struct_long_class_name_aset | PASS | PASS |
| test_method_object_poly_builtin_receiver | BUILDFAIL | BUILDFAIL (`undefined method 'method' for Array(Int64)`) |
| test_object_array_walk_param | BUILDFAIL | BUILDFAIL (`undefined method '[]?' for H`) |

0 PASS regressions, 0 new DIFF, 0 new EXITDIFF; two neutral moves to their own
next seams. Full gate green: reject PASS, manifest PASS (2,423 emitted / 9,159),
inventory PASS (33 rows), difference ledger agree=132 refuse=17 diverge=0.

## Conclusion

Land the one cast. HEAD expects 2,292 PASS / DIFF 33 / EXITDIFF 2 /
BUILDFAIL 96 / REFUSED 6,736.
