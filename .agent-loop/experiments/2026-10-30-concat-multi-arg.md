# Ruby's multi-argument `concat` is a chain of one-argument calls (iteration 334)

## Hypothesis

`test_string_concat_chain_long` BUILDFAILs at the sixty-link chain's
`.concat("3", "4")`:

```
Error: wrong number of arguments for 'SpStr#concat' (given 2, expected 1)
```

Ruby's `String#concat` takes any number of arguments (each appended, receiver
answered); so does `Array#concat` (each array appended). Crystal's
`SpStr#concat` and `Array#concat` take exactly one. A multi-argument call is
therefore a fold: `recv.concat(a).concat(b)`.

## Change

An arm in `cr_emit_call_special`: `concat` with two or more arguments and no
user-defined `concat` emits `(recv.concat(a0).concat(a1)…)`. No runtime edit,
so the emitted prelude of every other program is untouched.

## Result

Manifest delta is 2 programs: `test_string_concat_chain_long` BUILDFAIL→**PASS**;
`test_safe_nav_push_nil_array` unchanged BUILDFAIL. No new DIFF.

The rejection gate pinned the old refusal (`expect_refuse "Array#concat with
several arguments"`), which is now stale — the shape has an exact equivalent.
The case moved to the difference ledger as `expect_agree
"concat_multi_argument"` (it builds, runs, and agrees with CRuby for both the
Array and the mutable-String form), so the ledger now reads agree=106
refuse=19 diverge=3. Expected at HEAD: **PASS 1,239**, DIFF 66, BUILDFAIL 325,
REFUSED 6,307.
