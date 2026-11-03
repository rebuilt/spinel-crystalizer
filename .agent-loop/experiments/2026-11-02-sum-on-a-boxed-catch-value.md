# 2026-11-02 — `sum` on a boxed catch value (BUILDFAIL→PASS)

Iteration 529. Frontier: the `catch`/`throw` rung's last translation seam (the
state's "Remaining seams: `sum` on a boxed catch value"), picked after the two
larger clusters in the build-fail survey were measured as value-model rungs
(boxed-container stores: ~12 programs needing the parked poly-hash widening;
boxed `.n`/`walk` dispatch: the parked SpValue method surface).

## Measurement

    $ bin/spinel --target crystal test/catch_throw_string_value.rb -S
    n = sp_catch(sp_box(:num))  do
      raise SpThrow.new(sp_box(:num), sp_box([1_i64, 2_i64, 3_i64]))
    end
    p(n.sum())            # Error: undefined method 'sum' for SpValue

`sp_catch` answers a boxed `SpValue` whatever was thrown, and the catch arm
unboxes only the scalar kinds (`cr_unbox_fn`: Integer/Float/String/Symbol/Bool).
A container destination stays an `SpValue` while the analyzer types it
`Array(Int64)`, so every Array method on it is a build error — here `sum`.

## Change

1. `g->catch_boxed` (scope-keyed): the local-write wedge pins a `catch(...)`
   destination whose analyzer type has no scalar unbox. The guard mirrors the
   catch arm (`catch` with no receiver, one argument, a block, not a user
   method), so a program-defined `catch` is unaffected.
2. The `sum` arm treats such a receiver as a boxed carrier (`poly_recv`) and sets
   a new `uses_sum_boxed_any` switch.
3. A `uses_sum_boxed_any`-gated runtime overload `sp_sum_boxed(v : SpValue)` opens
   the box (`raw.as(SpBox).val`) and folds through the existing `sp_add_any` from
   Ruby's Integer 0: an empty Array answers 0, a Float promotes, a non-numeric
   element raises Ruby's `TypeError` text (a nil raw included: `nil can't be
   coerced into Integer`). The Hash arm folds `[k, v]` pairs from 0, which is the
   non-coercible pair Ruby's `Hash#sum` raises on, and an empty Hash answers 0.

The overload sits behind its own switch so the programs that already emit
`sp_sum_boxed(xs)` keep byte-identical emission.

## Result

The canary prints CRuby's four lines exactly. Emission manifest delta: exactly
`test_catch_throw_string_value`. Targeted subset (`test/*catch*.rb` +
`test/*sum*.rb`, 63 files; two are `promote_*` which the corpus list excludes):
**1 BUILDFAIL→PASS, 0 regressions**, 12 PASS / 3 BUILDFAIL / 4 DIFF held. The
`catch` family is now 7 PASS / 1 BUILDFAIL — the remainder is
`test_else_runs_ensure`'s `return` inside `ensure`, which needs the structural
"assign to a slot, unwind, then return" transform (a `return` in an ensure must
also swallow the pending exception, so it is not a local rewrite).

Gate green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Counts at HEAD:
**PASS 1,473 / DIFF 85 (0 fixable) / BUILDFAIL 316 / REFUSED 7,283**.
