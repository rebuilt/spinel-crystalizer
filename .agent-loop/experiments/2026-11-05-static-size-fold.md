# A statically decided `literal.size == n` arm is folded (1 BUILDFAIL→PASS)

Date: 2026-11-05 (iteration 723).

## Frontier item

The 719 exposure `test_splat_typed_scalar_into_builtin`: the splat desugar emits
one arm per argument count (`if <spls>.length == 0 … elsif <spls>.length == 1 …`),
and when the spread is statically empty (a nil source) the only LIVE arm is
count 0 — but Crystal still type-checks the dead arms, and one of them passes a
boxed empty-array element to `Array#first`, which does not compile
(`expected argument #1 … to be Int, not SpValue`).

Iteration 722 measured this and could not find the arm (the predicate's `.size`
receiver was not recognized) because Prism spells the comparison with `length`,
which `cr_translate_name` later prints as `.size()`.

## Implemented

`cr_emit_if` now folds a statically decided predicate (`cr_static_cmp`):

* the predicate is `==`/`!=` between `<container>.size`/`.length` (with
  parentheses unwrapped via `cr_peek`) and an integer literal;
* the container is an array/hash literal with no splat element and only PURE
  elements (so dropping its evaluation is unobservable), OR an empty container
  constructor (`Array(…)`/`Hash(…)` with no arguments, the desugar's spelling);
* the taken branch is emitted alone (`cr_emit_if_folded`), the else chain and
  `nil` included.

## Result

`test_splat_typed_scalar_into_builtin` BUILDFAIL→**PASS**, byte-identical to
CRuby (all five splat shapes, including `[1,2].first(*nil)`). Manifest delta:
exactly ONE program. No PASS regressions, no new DIFF.

Gate: the full `crystal_agent_gate.sh` at `JOBS=12`.
