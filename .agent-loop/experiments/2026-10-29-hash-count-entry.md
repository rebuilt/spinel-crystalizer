# `Hash#count(item)` counts entries (DIFF→PASS)

Date: 2026-10-29 (iteration 259)
Frontier item: the DIFF list's smallest divergences; `test_count_uses_equality`
differed on one line (`h.count([:a, 1])` answered 0 where CRuby answers 1).

## Semantics

`Enumerable#count(item)` compares with `==`. On a `Hash` the elements are
ENTRIES, which Ruby exposes as `[key, value]` Arrays, so
`{a: 1, b: 2}.count([:a, 1])` is 1. Crystal's Hash yields a Tuple `{a, 1}`, and
`{a, 1} == [:a, 1]` is false for any argument — so the emitted `h.count(x)`
emitted natively answered 0. (`h.count(Array)` is 0 in both languages: an entry
Array never equals the `Array` class object.)

## Fix

An arm for `count` with one argument and no block on a hash receiver emits
`sp_hash_count(h, x)`, which counts entries whose `[key, value]` Array `==` the
argument (a helper pair: `Array` vs `Array` compares element-wise, anything else
is false — Ruby's `[..] == non_array`). The `===`-based predicates (`any?`,
`none?`, `one?`) already matched and are untouched.

## Measurement

Manifest delta is exactly one program: `test_count_uses_equality` **DIFF → PASS**,
byte-identical to CRuby. 0 PASS lost.

Expected at HEAD: **PASS 1,122**, DIFF 67, BUILDFAIL 323, REFUSED 6,425. The
`test_count_uses_equality` inventory row goes stale and must be removed at the
next adoption.
