# 2026-11-02 — a typed Hash argument to a widened parameter is refused by name (2 BUILDFAIL→REFUSED)

Iteration 532. Frontier: the typed-container store family, the largest BUILDFAIL
cluster in the survey (`expected argument #N to 'Hash(…)#[]=' to be …`, six
bucket rows, ~12 programs). The item was scoped to a MEASUREMENT first, because
the state records the full widening (boxed callers) as a parked value model.

## Measurement

    def st(z) = (z["k"] = "v"; z)
    h = {a: 1}
    p st(h)      # Error: expected argument #1 to 'Hash(Symbol, Int64)#[]=' to be Symbol, not String

Three findings, each probed:

1. `p st({})` works: an EMPTY literal at a widened parameter is emitted
   `Hash(SpValue, SpValue).new` (the `want_poly_hash` path).
2. `p st({a: 1})`, `h = {a: 1}; p st(h)` and the sequence / method-answer forms
   all fail: the analyzer DOES type the literal (and the local) as
   `TY_POLY_POLY_HASH`, but the emitter's non-empty literal arm keeps the
   literal's own key/value types, so the widened slot rejects the call.
3. A candidate fix — emit the boxed `Hash(SpValue, SpValue)` for EVERY
   poly-typed non-empty literal — was built and MEASURED: it changes 35
   programs and answers **+3 PASS / 7 PASS→BUILDFAIL / 2 PASS→DIFF**. The
   analyzer marks many literals poly for reasons a widened slot never sees
   (`{1 => 2, "a" => "b"}`, `Hash#to_a`, `==`, `regexp` keys), so the blanket
   spelling is not the gate. Reverted.

So the honest interim step is a NAMED REFUSAL at the call site: Ruby widens the
caller's hash, and a copy (`sp_hash_box`) would break the aliasing the callee's
stores rely on (iteration 170 measured that for ivars), so the emitter cannot
translate the shape yet.

## Change

A refusal in `cr_emit_arg1`, fired only when all of these hold:

- the callee parameter's analyzer type is `TY_POLY_POLY_HASH` AND it carries
  `push_widened` — the flag the analyzer sets when a STORE THROUGH the parameter
  carried a key/value kind the parameter's variant could not hold (a benign
  poly-typed parameter, e.g. one that only reads the hash, does not have it);
- the argument is a NON-EMPTY hash literal, or a local every one of whose writes
  is one, and it is not a pinned boxed slot (`cr_hash_arg_concrete`). Those are
  the shapes whose emitted spelling is a concrete `Hash(K, V)`; the empty
  literal, `Hash.new`, a method's answer and a pinned carrier are left alone
  because they keep the boxed spelling.

The message names the construct: "a typed Hash passed to a parameter that stores
keys or values of other kinds (Ruby widens the hash; Crystal's Hash(K, V) cannot
hold the pair)".

## Result

Emission manifest delta is exactly two programs, both baselined BUILDFAIL:
`test_hash_one_class_values_param` and `test_update_typed_and_boxed_param_sources`
now refuse by name instead of shipping invalid Crystal. Re-measured over ALL
587 hash-named corpus programs: **2 BUILDFAIL→REFUSED, 0 regressions**
(142 PASS / 31 BUILDFAIL / 6 DIFF / 408 REFUSED). Gate green (`JOBS=12`, ledger
agree=107 refuse=19 diverge=2). Counts at HEAD: **PASS 1,475 / DIFF 85 (0
fixable) / BUILDFAIL 312 / REFUSED 7,285**.

NEXT (measured, not attempted): the real translation needs the widened slot to
carry the boxed spelling FROM THE CALLER — the literal/spelling must follow only
the `push_widened` evidence, not every poly-typed literal — and the aliasing rule
(`@h`/`h` stores visible through the caller) then holds because the caller's hash
IS the boxed one. That is a rung, not a step.
