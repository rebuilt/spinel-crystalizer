# Class names come from the entity, not from the runtime de-mangler

Date: 2026-11-01 (iteration 468). Frontier: the demangler's repeated-prefix
rendering left open by iteration 466 (`B::D::B__D__Foo` vs Ruby's `B::D::Foo`).

## Question

A class declared through a QUALIFIED path (`class D::Foo` inside `module B`) is
emitted inside a reopening of `D`, so its Crystal name is `B::D::B__D__Foo`.
The runtime `sp_demangle_class_name` strips a segment prefix only when it
matches the PREVIOUS path segment (`Outer::Outer__B` -> `Outer::B`), so the
doubled form above stays wrong for `.name`, and for the class values
`superclass`/`ancestors` build (both went through the runtime de-mangler).

## Measurement

The compiler already answers the Ruby-visible name of a class:
`class_ruby_name(Compiler *, int ci)` (codegen.c) walks the enclosing chain and
takes the segment after the last `__`, so it answers `B::D::Foo` for the class
above and `B::Foo` for `class Foo` inside `module B`. Emitting it STATICALLY
removes the runtime guess entirely.

## Implementation

- `superclass` (iteration 462) and `ancestors` (iteration 463) now spell each
  entry with `class_ruby_name` instead of `SpClassName.new(sp_demangle_class_name(...))`.
- The `.name`/`.to_s`/`.inspect` arm on a class constant emits the static name
  when the constant resolves to a user class, and keeps the runtime de-mangler
  only as the fallback (no user class found).
- A forward declaration of `class_ruby_name` was added to `codegen_crystal.c`
  (it lives in relation to codegen.c; without it C assumed an `int` return).

## Result

Manifest delta is 11 programs. A targeted run of all eleven: no PASS regression,
no new DIFF, and the only status change is iteration 466's own
(`test_nested_class_inherits_outer_same_name` BUILDFAIL→PASS, which the baseline
has not adopted yet). The probe that started this item now matches CRuby
(`p B::D::Foo.name` is `"B::D::Foo"`), and the two remaining co-cases
(`test_compact_path_ancestor_parent`, `test_compact_path_object_parent`) keep
their BUILDFAIL on the same next seam (`Document::Invoice::Document__Invoice__Line`
— a doubly-qualified path whose declaration is emitted in the wrong module;
that is the follow-up).

No PASS change. Gate green (inventory unchanged -- the row stays until the next
full run -- ledger agree=107 refuse=19 diverge=2).

Expected at HEAD: PASS 1,404, DIFF 93 (3 fixable), BUILDFAIL 315, REFUSED 7,345.
