# `Klass.ancestors` answered as an array of class values

Date: 2026-11-01 (iteration 463). Frontier: the class-value surface beside
`superclass` (iteration 462). `test_nested_class_inherits_outer_same_name`
stopped on `A::Foo.ancestors.take(2)`.

## Measurement

- Crystal types have no `ancestors`; Ruby answers the ancestry as Class values,
  which `p` renders by name: `[A::Foo, Foo, Object, Kernel, BasicObject]`, and
  `[Foo2, Comparable, Object, Kernel, BasicObject]` when a module is included.
- `ClassInfo` records the parent chain and the includes
  (`included_mods`/`prepended_mods`, `enum_inc_at`, `cmp_inc_at`,
  `cmp_prepended`/`enum_prepended`), so the chain is statically known — but the
  ORDER among includes is Ruby-lookup detail the emitter does not model. The arm
  therefore fires only when no class in the chain includes or prepends anything,
  and otherwise keeps the old path (an honest build error, not a wrong order).

## Implementation

`superclass`'s sibling arm: `Klass.ancestors` (no args, no block, constant
receiver, user class without its own `ancestors` singleton) emits a parenthesized
`[...] of SpClassName` literal — the demangled chain from the class to Object,
then `Kernel` and `BasicObject` — with `uses_demangle_class` set. The parentheses
are required: `[...] of T.first(2)` parses as a type expression otherwise.

## Result

Manifest delta is 2 programs:

```
test_class_paren_superclass             REFUSED   -> PASS
test_nested_class_inherits_outer_same_name BUILDFAIL -> BUILDFAIL
```

The second program now gets past `ancestors` and stops on a different seam:
`class D::Foo < Foo` inside `module B` is used as `B::D::B__D__Foo` while its
declaration is spelled differently (`undefined constant B::D::B__D__Foo`) — a
nested constant-path spelling bug for the next item.

No PASS regression, no new DIFF. Gate green (inventory unchanged -- the row
stays until the next full run -- ledger agree=107 refuse=19 diverge=2).

Expected at HEAD: **PASS 1,402**, DIFF 93 (3 fixable), BUILDFAIL **317**,
REFUSED **7,345**.
