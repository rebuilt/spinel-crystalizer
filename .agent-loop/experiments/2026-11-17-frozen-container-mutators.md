# The frozen container MUTATORS (Hash delete/clear/replace/merge!)

Date: 2026-11-17 (driver iteration 5)

## Question

Iteration 4 claimed a container `freeze` only when the whole program mutates a
container through the one site the emitter checks (a single-index compound
store); every other container mutator kept the refusal, which is why
`test/issue_3001` (freeze a hash, then `delete`/`clear`/`merge!`/`replace`
under `rescue`) was still REFUSED. Can those four mutators be checked at the
call site without changing any other program?

## Measurement 1 — CRuby's answer

    $ ruby test/issue_3001.rb
    FrozenError
    {a: 1, b: 2}
    FrozenError
    FrozenError
    FrozenError
    1
    {}

So each frozen-hash mutator raises `FrozenError` (the receiver keeps its
entries) and the same calls on an unfrozen hash answer normally
(`delete` -> the removed value, `clear`/`merge!`/`replace` -> the receiver).

## Measurement 2 — where the emitter can put the check

A hand-patched `/tmp/exp/frzm/p3.cr` (built from the emitter's own prelude)
using

```crystal
(SpFrz.check(h); h.delete(:a))
(SpFrz.check(h); h.clear())
(SpFrz.check(h); h.merge!({ :c => 3_i64 }))
(SpFrz.check(h); sp_hash_replace(h, { :z => 9_i64 }))
(SpFrz.check(g); g.delete(:a))
```

printed the reference output byte for byte. Reading the receiver twice is
harmless (the gate only claims a plain local/ivar read) and the check placed
BEFORE the argument is unobservable only when the argument has no side effect,
so the gate also requires the argument to be effect-free.

## Measurement 3 — the shapes the corpus needs

Of the named programs, only `issue_3001` has all four mutators on a
concrete Hash with literal arguments. `array_clear_frozen_guard`,
`poly_array_clear_stmt_frozen` and `array_concat_frozen_misfit_fallback` are
Array receivers (not claimed by `cr_frz_hash_key_kind`), and
`hash_merge_bang_boxed_argument` merges a POLY value (the receiver kind is not
a concrete hash), so each keeps its refusal.

## Gate

One predicate, `cr_frz_hash_mutator`, is read by both the scan and the
emitter, so a claimed program can never let a mutation through unchecked: a
concrete `Hash(K, V)` receiver with no user method of that name, no block, a
plain local/ivar receiver, an effect-free argument, and an argument of the
receiver's own key/hash kind. The emitter arm is gated on
`g->uses_container_freeze`, so a program without a container `freeze` is
untouched (the first version omitted that gate and re-emitted 14 unrelated
hash-mutator programs; the manifest delta caught it).

## Result

Manifest delta is EXACTLY one program, `test/issue_3001`
(REFUSED -> emitted), and it runs **PASS**, byte-identical to CRuby. Five
neighbouring baselined PASSes (`test_frozen_hash_opassign_guard`,
`test_frozen_mutation_arg_eval_order`, `test_hash_clear`,
`test_hash_delete_returns_value`, `test_hash_merge_bang`) re-ran PASS. 0 PASS
regressions, no new DIFF.

Counts at HEAD: PASS 2,020 / DIFF 33 / BUILDFAIL 110 / REFUSED 6,994.
