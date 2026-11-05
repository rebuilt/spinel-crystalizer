# `Hash#value?` is `has_value?` (1 REFUSED→PASS, 1 exposure)

Date: 2026-11-05 (iteration 692)
Item: the survey's per-name refusal `value?` (20 programs; "Crystal's Hash has no
value?").

## Measurement

Ruby's `Hash#value?(v)` IS `Hash#has_value?(v)`, which Crystal defines — a pure
alias, no helper needed. Probe: `{a: 1, b: 2}.value?(2)` → `true`, `value?(3)` →
`false`, identical to CRuby.

## Change

* `cr_missing_method`: the Hash `value?` refusal entry is removed (the name is
  translated instead);
* `cr_translate_name`: `value?` → `has_value?` for a hash receiver with no user
  method of the name.

## Validation

* Manifest delta 2 programs, both emitted and run: `test_hash_value_p`
  **REFUSED→PASS**, plus one recorded REFUSED→BUILDFAIL exposure
  (`test_splat_builtin_predicate_family`, which then fails at
  `wrong number of arguments for 'Hash(Symbol, Int64)#delete' (given 2,
  expected 1)` — a different seam). **0 PASS regressions.**
* Gate green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2).

Counts at HEAD: **PASS 1,592 expected / DIFF 32 / EXITDIFF 2 / BUILDFAIL 274
expected / REFUSED 7,259** (the 1,588 / 272 / 7,265 baseline plus 686, 687 and
this iteration).

## Note

Only two of the `value?`-naming programs reached the alias: the rest refuse
earlier (other constructs), so the alias's corpus surface is small.
