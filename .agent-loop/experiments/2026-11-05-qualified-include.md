# `include A::B` with a QUALIFIED module path (2 REFUSED→PASS, 1 exposure)

Date: 2026-11-05 (iteration 722).

## Frontier item

The `side-effecting statement in a class/module body` sole-obstacle bucket (31
programs). Sampling showed `include A::B` (a qualified module path) was refused
by `cr_include_decl`, whose comment said the leaf alone is ambiguous and the
analyzer's transplant used the flat `A_B` name — so the whole include was
refused rather than mis-emitted.

## Implemented

`cr_include_decl` now handles a `ConstantPathNode` argument by emitting
`include <full path>` (a new `cr_emit_const_path_text` walks the parent chain and
prints `A::B`), instead of the leaf. The path names exactly the module the
analyzer resolved, so the ambiguity that justified the refusal is gone; the
statement is skipped for builtin mixins exactly as before.

## Result

`test_include_constant_path` and `test_reader_over_inherited_def_same_leaf`
REFUSED→**PASS**, byte-identical to CRuby; a `module A; module B; …; class C;
include A::B; end` probe prints "hi" in both languages. Manifest delta 3
programs: the two gains plus one REFUSED→BUILDFAIL exposure
(`test_compact_class_path_namespace`, whose next seam is the naming model — a
class written as a top-level `class WebPush::Connections` is declared under a
different path than `WebPush::Connections::Stages` resolves to). No PASS
regressions, no new DIFF.

Gate: the full `crystal_agent_gate.sh` at `JOBS=12`.
