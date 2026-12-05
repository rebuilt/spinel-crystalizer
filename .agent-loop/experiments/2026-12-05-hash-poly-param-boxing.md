# 2026-12-05 — a poly (collapsed) hash parameter that stores: box the call-site literal

Iteration 22 of the 2026-12-04 run. Item: `test/hash_one_class_values_param`
(BUILDFAIL) — "a Hash PARAMETER storing a value of another kind — extend the
hash-argument boxing scan to the SYMBOL-keyed and class-value shapes".

## Hypothesis

Iteration 534's `cr_scan_hash_arg_boxing` marks a caller's hash literal as the
boxed `Hash(SpValue, SpValue)` carrier when the callee stores into the
parameter. It gated on `pl->type == TY_POLY_POLY_HASH`; `fill_sym`'s parameter
is `TY_POLY` (the scalar a parameter whose call sites disagree collapses to),
so the `{n: 8}` literal stayed concrete and `Hash(Symbol, Int64)#[]=` rejected
the boxed store helper's `Sp_Box`.

## Measurements

Instrumented the scan (`CR_DBG_HASHBOX`): `fill_sym p=env type=50` — type 50 is
`TY_POLY`, while the sibling methods' `env` is type 30 (`TY_POLY_POLY_HASH`).

First build error at HEAD:

```
prog.cr:262:13: Error: expected argument #2 to 'Hash(Symbol, Int64)#[]='
to be Int64, not Sp_Box
```

Hand-patched the emitted `.cr` so only the call site was boxed
(`fill_sym({ sp_box(:n) => sp_box(8_i64) })`). It BUILT (the reads work: a raw
key on `Hash(SpValue, SpValue)` matches the boxed key through `SpValue#==(Raw)`,
which the existing `TY_POLY_POLY_HASH` parameter reads already rely on), but
then crashed at run time:

```
Unhandled exception: undefined method '+' for an instance of SpValue
  from sp_binop_bad ... sp_add_any ... fill_add
```

`fill_add`'s `n = env["n"]` is an `SpValue` for the boxed instantiation, and
`n + 1` emits `sp_add_any(n, 1_i64)`; the helper's arms are `(Int,Int)`,
`(Float,…)`, `(String,String)`, `(Array,Array)`, `(SpValue,SpValue)` and the
generic `(x,y)` — so `(SpValue, Int64)` falls to the generic and raises.

## Conclusion / landed change

Two pieces, both measured:

1. `cr_scan_hash_arg_boxing` accepts a `TY_POLY` parameter as well as
   `TY_POLY_POLY_HASH` (the callee's store already goes through
   `sp_hash_store_any` because `poly_store` includes `TY_POLY`, so the caller's
   literal must be boxed too).
2. A new `sp_add_any(x : SpValue, y)` overload unboxes the left operand and
   re-dispatches to the typed arms (falling through to `sp_binop_bad` with
   Ruby's text for a mismatched kind). The `(SpValue, SpValue)` arm stays more
   specific and wins for two boxes.

With both, the target is byte-identical to CRuby. Manifest delta is exactly the
92 programs that carry the `uses_add_any` helper (the new overload rewrites the
helper text); the only status moves over that set are the target
BUILDFAIL→PASS and the pre-existing n264 `test_reduce_no_init_hash_merge`
DIFF→PASS (its baseline row predates n264). All 9 handoff canaries PASS.

The wider "one emitted spelling per poly-hash parameter" BLOCKERS row stays
parked for the container shapes that still need it; this slice only covers a
parameter whose store already goes through `sp_hash_store_any`.
