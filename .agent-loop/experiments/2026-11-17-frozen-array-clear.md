# Frozen Array#clear on the container-freeze model

Date: 2026-11-17 (driver iteration 3).

## Hypothesis

`test/array_clear_frozen_guard` and `test/poly_array_clear_stmt_frozen` are
refused at the `freeze` call only because `cr_frz_hash_mutator` (read by both
`cr_scan_container_freeze` and the emitter's `SpFrz.check` wrap) is Hash-shaped:
`ty_is_hash` on the receiver, and the argument rules assume a Hash key/value.
An Array receiver's `clear` takes no argument, and Crystal's `Array#clear` is
Ruby's answer (`nil`, empties in place), so the same predicate can claim it.

Checks run before writing code:

```sh
for f in test/array_clear_frozen_guard.rb test/poly_array_clear_stmt_frozen.rb; do
  SPINEL_CRYSTAL_WHYS=1 bin/spinel --target crystal $f -S 2>&1 >/dev/null | head -3
done
# both: method 'freeze' is not available on this receiver (unsupported=1)
```

So the refusal is upstream of the mutator arm, at the freeze emit site, which
requires `g->uses_container_freeze`; the scan never sets it because the array
`clear` was `unchecked`.

Probe that the mixed literal needs no boxing for the message (the emitted form
was read from a freeze-free twin, `/tmp/exp/frozen-array/t1.rb`):
`[1, "x"]` emits `Array(Int64 | String)` and `p`/`inspect` print
`[1, "x"]`, while `sp_ruby_class_name` strips the `(…)` and answers `Array`.

## Change

`cr_frz_hash_mutator` now accepts `ty_is_hash(rt) || ty_is_array(rt) ||
ty_is_obj_array(rt)`, keeps the pinned-carrier rejection for a Hash, allows it
for an Array (`Array(SpValue)` has `clear`), and returns the `clear`/no-argument
answer for an Array before the Hash argument rules. No other Array mutator is
claimed, so a program that also pushes/concat/shovels at a frozen Array keeps
its whole-program refusal.

## Result

Manifest delta is exactly the two targets (2,165 -> 2,167 emitted):
`test_array_clear_frozen_guard` REFUSED -> PASS and
`test_poly_array_clear_stmt_frozen` REFUSED -> PASS, both byte-identical to
CRuby 4.0.9 through `scripts/crystal_corpus.sh` (2/2 PASS).
`test/array_concat_frozen_misfit_fallback` stays refused (its `concat` is not
claimed), as expected.

## Conclusion

The Array `clear` half of the frozen container model is closed. The still
refused `array_concat_frozen_misfit_fallback` needs the `to_ary` /
argument-order misfit route and remains a later rung.
