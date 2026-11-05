# A multi-argument `Array#append` is `push` (1 REFUSED→PASS)

Date: 2026-11-05 (iteration 686)
Item: the survey's per-name refusal `append` (7 programs), taken at the one
sub-shape whose translation is exact.

## First measurement

`append` was refused by the container table with the oddly self-contradictory
message `Crystal spells Array#append `push`` — the emitter knew the translation
but refused it, because the push arm's boxed/lifted receiver machinery was added
after that entry.

Translating EVERY `Array#append` was measured first: the manifest delta was 7
programs with **1 REFUSED→PASS** (`test_array_push_multi_arg`) and **5
REFUSED→BUILDFAIL exposures** (`test_array_local_append_prepend_widen`,
`test_array_push_lift_root`, `test_array_push_lift_splat`,
`test_ptr_array_push_poly_value`, `test_push_onto_fresh_typed_array`) — the
one-argument receivers still hit lifted/boxed shapes the push arm does not cover.

## Change

Gate the translation to the MULTI-argument form only (`argc >= 2`), where Ruby's
`append(a, b, …)` and Crystal's `push(a, b, …)` agree exactly and the push path's
multi-argument handling applies:

* `cr_missing_method`: an `append` with fewer than two arguments keeps the named
  refusal;
* `cr_translate_name`: `append` → `push` for an Array/object-array receiver with
  two or more arguments.

## Validation

* Manifest delta is exactly 1 program, **REFUSED→PASS**
  (`test_array_push_multi_arg`), with **0 regressions** and no exposures.
* Gate green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2).

Counts at HEAD: **PASS 1,589 expected / DIFF 32 / EXITDIFF 2 / BUILDFAIL 272 /
REFUSED 7,264**.
