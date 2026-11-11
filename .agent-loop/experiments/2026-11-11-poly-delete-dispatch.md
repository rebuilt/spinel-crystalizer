# `delete` on a boxed/poly receiver — kind dispatch (iteration 905)

## Hypothesis

`test/poly_delete_dispatch` stops at

```
undefined method 'delete' for Int64 (compile-time type is
  Array(Int64) | Hash(String, Int64) | Int64 | String)
```

because the emitter has no `delete` arm for a receiver the analyzer left
POLY/UNKNOWN (the poly `sp_*_any` family at `cr_emit_call` covers
first/shift/flatten/slice/assoc/rassoc but not `delete`). Ruby's answers per
runtime kind are: Hash → the deleted value and the pair is gone (or nil),
Array → the last equal object (or nil), String → the stripped copy, any other
kind → NoMethodError. A helper with one arm per kind should reproduce all of
them, so the program is a one-helper rung.

## Experiment

1. Probe (`/tmp/exp/poly-delete/probe.rb`): `p opts[:map].first` emits
   `sp_first_any(h)`, so the receiver of `h = opts[:map]` reaches the poly arm
   (`srt == TY_POLY`). The last line's `mm = [m, nil].first` is emitted as
   `mm = m` (the element fold), and `k = opts[:n]` is the same union, so the
   concrete `Hash(Int64, String)` receives a foreign-typed key.
2. Standalone Crystal probe (`/tmp/exp/poly-delete/h.cr`) with the proposed
   overload set over the exact union type:
   - `sp_delete_any(a : Array, v)` → `a.delete(v)`
   - `sp_delete_any(h : Hash, k)` → find the key by
     `x.class == k.class && x == k`, then `h.delete(found)`; nil on a miss
   - `sp_delete_any(s : String, a : String | SpStr)` → `s.delete(a)` and a
     raising arm for any other argument kind (Ruby's TypeError)
   - `sp_delete_any(x, a)` → NoMethodError with Ruby's text
   Crystal resolves the union receiver per member and prefers the specific
   arms. Output byte-identical to CRuby
   (`7 / {} / 2 / [1, 3] / "bnn" / "one"`).
3. Measured trap: the first version (only the ENV exclusion) also fired on
   `ENV.delete(...)` (Crystal's ENV has its own `delete`) and on a poly
   receiver whose runtime object has a PROGRAM-defined `delete`
   (`test/share_strings_builtin_fallback_arguments`: `p reader.delete(value)`
   is the user method). Both are PASS→DIFF/BUILDFAIL regressions; the arm is
   now skipped when the receiver is the ENV constant and when any scope in the
   program is named `delete` (instance or singleton).

## Result

`test/poly_delete_dispatch` BUILDFAIL→**PASS** byte-identically to CRuby.
Manifest delta is exactly 5 programs: the target, two baselined PASSes that
reach the same helper (`test_yield_receiver_builtin_more_array_hash_shared`,
`test_poly_each_mutating_block`) and two BUILDFAILs that stay BUILDFAIL
(`test_poly_str_hash_keys_boxed`, `test_boxed_transform_poly_answer`). The
5-program corpus subset reports 3 PASS / 2 BUILDFAIL, no other transition.
Also probed the raising arm directly (`x = opts[:n]; x.delete(1)`): the
emitted program raises `NoMethodError / undefined method 'delete' for an
instance of Integer`, matching CRuby 4.0.

Gate green. Counts at HEAD: **PASS 1,824 / DIFF 31 / BUILDFAIL 153 / REFUSED
7,150**.
