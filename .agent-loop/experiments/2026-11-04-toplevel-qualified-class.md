# A top-level qualified class declaration opens its declaring module (1 REFUSED→PASS)

Date: 2026-11-04 (iteration 659)
Item: `STATE.md` frontier (6) — the REFUSED→BUILDFAIL exposure iteration 658
created (`test_namespaced_class_named_like_builtin_module`).

## First measurement

```sh
bin/spinel --target crystal test/namespaced_class_named_like_builtin_module.rb -S > p.cr
crystal build --release -o p.bin p.cr
# Error: undefined constant Text::Text__Comparable
```

The emitted program declared `class Text__Comparable` at the TOP LEVEL (after
`module Text … end` had closed), while every use site spelled
`Text::Text__Comparable` — exactly the mangled name the emitter writes inside
the declaring module. The nested-in-a-body path (iteration 466/467) already
opens the declaring module for a QUALIFIED `class D::Foo`, but the top-level
Pass 1 declaration did not.

## Change

`cr_emit_class`'s Pass 1 top-level loop now wraps a qualified declaration
(`class Text::Comparable`, a `ConstantPathNode`) whose `enclosing_class` is an
emitted type in `module <enclosing emitted name>` … `end`, the same shape the
nested path uses. The box/`sp_box_send` overloads stay at the top level where
their call sites resolve.

## Validation

* `test_namespaced_class_named_like_builtin_module` is byte-identical to CRuby
  (it printed `"low disk" / Reports::Warning / :report / 8 / 4.0 / 3 / Module`).
* Manifest delta is exactly 3 programs; all three were emitted and run:
  `test_namespaced_class_named_like_builtin_module` **REFUSED→PASS**, and the two
  baselined PASSes that contain a top-level qualified declaration
  (`test_class_named_like_builtin_module_path`,
  `test_class_named_like_native_class`) hold their PASS — **0 regressions**.
* Gate green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2).

Counts at HEAD: **PASS 1,570 expected / DIFF 32 expected / BUILDFAIL 283
expected / REFUSED 7,271**. The iteration-658 exposure is gone (BUILDFAIL back
to 283) and no inventory row is involved (the target was REFUSED, not DIFF).

## Note

Crystal accepts `module A::B` as a reopening of an already-defined path, which
is what makes the wrapper safe for a deeply namespaced enclosing type.
