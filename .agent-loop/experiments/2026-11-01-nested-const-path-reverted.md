# Nested constant-path spelling — measured and reverted

Date: 2026-11-01 (iteration 464). Frontier: the remaining blocker of
`test_nested_class_inherits_outer_same_name` (iteration 463 left it on
`undefined constant B::D::B__D__Foo`).

## Question

```ruby
module B
  class Foo; def base = :b; end
  module C
    class Foo < Foo; end
  end
  module D; end
  class D::Foo < Foo; end      # B::D::Foo
end
p B::D::Foo.superclass, B::D::Foo.new.base
```

The use site was emitted `B::D::B__D__Foo.new` while the declaration is
`module B; ...; class B__D__Foo < B::B__Foo; end; end`, i.e. `B::B__D__Foo`.

## Measurement

- The declaration placement is right: `class D::Foo` inside `module B` is
  emitted directly in module B (its lexical enclosing class), and the header is
  `class B__D__Foo`.
- The USE site's spelling carries a `B::D::` prefix, i.e. it is built by
  `cr_emitted_class_name`, which walks `enclosing_class`. For this class that
  walk yields `B::D::` — while the emitted declaration sits in `B`. So the
  disagreement is in the class table's parentage for a `class D::Foo`
  declaration, not in the constant-path printer.
- Teaching `cr_emit_const_path` to prefer a user class's own emitted name did
  not change the site (the node is not reaching that function) and it REGRESSED
  `test_class_named_like_native_class` (PASS→BUILDFAIL), so it was reverted.

## Conclusion

Reverted; no source change, no PASS move. The next attempt must fix the class
table itself: a class declared through a qualified constant path
(`class D::Foo` inside `module B`) must have its `enclosing_class` (and hence
both the declaration placement and `cr_emitted_class_name`) agree with the
resolved constant (B), and the use-site resolver must agree with it. Measure by
dumping `enclosing_class`/`parent` for `B::D::Foo` and `B::C::Foo` before any
emitter change; `test_compact_path_ancestor_parent` and
`test_const_alias_class_case_when` (both BUILDFAIL, both in the same
constant-path family) are the co-cases to keep in the measurement.
