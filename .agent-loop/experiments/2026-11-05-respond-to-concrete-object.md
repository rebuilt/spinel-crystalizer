# `respond_to?` on a concrete user object folds from the method table
(iteration 744, 2026-11-05)

## Item

The per-name refusal remainder (`respond_to?`, 58 first-obstacle programs) —
a bounded slice instead of the class-VALUE rung measured last turn.

## Measurement

The emitter refuses `respond_to?` wholesale ("Crystal's Object has no such
method"). On a receiver whose type is a CONCRETE user class the answer is
static: Ruby reports true iff the class (or an ancestor) has the instance
method, an attr reader, or the attr writer named `m=`; the symbol argument is
usually a literal.

## Change

`cr_emit_call_special` folds `obj.respond_to?(:name)` (one or two arguments,
literal Symbol) for `ty_is_object` receivers into `true`/`false`, through
`cr_class_answers_method`: it walks the emitted ancestor chain checking
instance defs, `readers[]`, `writers[]` (both `m` and the `m=` base) and the
synthesized Struct member surface. A program-defined `respond_to?` wins
(`cr_user_method_ok`), and a poly/class/builtin receiver keeps the existing
path — so the fold is exact for the shape it claims.

## Result

Manifest delta 7 programs, all REFUSED→emitted; the subset re-ran with
**3 REFUSED→PASS** and 0 PASS regressions, 0 new DIFF:

- `test_class_eval_string_static` REFUSED→**PASS**
- `test_class_header_alias_between_headers` REFUSED→**PASS**
- `test_class_header_alias_chain` REFUSED→**PASS**

with four recorded exposures at their real next seams:
`test_array_empty_and_pattern`, `test_class_header_alias_other_scope`,
`test_compact_class_path_same_leaf`, `test_struct_block_define_method_cond`
REFUSED→BUILDFAIL.

Gate green (manifest PASS, inventory PASS at 32 rows with the stale `display`
row, ledger agree=108 refuse=19 diverge=2). Counts at HEAD expected: **PASS
1,650 / DIFF 31 / EXITDIFF 2 / BUILDFAIL 264 / REFUSED 7,212**.
