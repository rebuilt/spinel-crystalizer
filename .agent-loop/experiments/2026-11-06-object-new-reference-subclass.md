# `Object.new` is a Reference subclass when the program reopens Object

(iteration 762, 2026-11-06)

## Item

The BUILDFAIL singleton `test_object_method_poly_receiver`
(`undefined method 'new' for Object.class`). The program reopens Object with
`kind`/`tag`, then instantiates it (`Object.new`) and calls those methods on a
poly receiver.

## Measurement

Crystal's `Object` is abstract and cannot be instantiated: `Object.new` fails
with "abstract `def Object#to_s(io : IO)` must be implemented", and a plain
`class SpObject < Object` fails on the abstract `==`/`to_s`. `class X <
Reference` compiles, IS an Object (`is_a?(Object)` true) and inherits the
reopened Object instance methods (`Reference` implements the abstract surface).

Widening the translation unconditionally was measured to turn three REFUSED
programs into DIFFs (`test_issue_3017`, `test_poly_object_default_render`,
`test_ruby_engine_guarded_return`): they print/compare/reflect a bare
`Object.new`, where Crystal's Reference rendering and `<=>` answer differently
from Ruby's Object. None of them reopens Object.

## Change

`Object.new` with no arguments is emitted as `SpRbObject.new()` (a
`class SpRbObject < Reference` appended only when used) ONLY when the program
declares a `class Object` body (`comp_class_index("Object")` with a `def_node`).
Every other `Object.new` keeps today's refusal.

## Result

Manifest delta exactly ONE program:
`test_object_method_poly_receiver` BUILDFAIL->**PASS**, byte-identical to CRuby.
No PASS regression, no new DIFF. Gate green (`JOBS=12`; manifest PASS,
inventory PASS at 32 rows, ledger agree=108 refuse=19 diverge=2).

Separately measured this turn: `test_split_nil_poly_receiver` is a LATENT PASS
at the base commit (its emission did not change in 757-761); it was baselined
BUILDFAIL and is now counted. Counts at HEAD expected: **PASS 1,672 / DIFF 32 /
EXITDIFF 2 / BUILDFAIL 246 / REFUSED 7,208**.
