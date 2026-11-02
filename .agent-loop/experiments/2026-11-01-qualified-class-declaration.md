# A qualified class declaration is emitted in its declaring module

Date: 2026-11-01 (iteration 466). Frontier: the class-table `enclosing_class`
question left open by iteration 464's revert.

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

The use site was emitted `B::D::B__D__Foo.new` while the declaration sat in
`module B` (`class B__D__Foo`), so the program failed with `undefined constant
B::D::B__D__Foo`.

## Measurement

- The class table is self-consistent: the analyzer sets `enclosing_class` from
  the QUALIFIED path (`D`), and `cr_emitted_class_name` answers
  `B::D::B__D__Foo` — that is the name every use site, annotation and
  `sp_box` overload is built from.
- The DECLARATION, however, was placed by lexical nesting (`module B`'s body),
  giving `B::B__D__Foo`. So both spellings existed for one class.
- A first cut wrapped the declaration whenever the enclosing names differed;
  that also fired for a LEXICALLY nested class (`module C; class Foo`) and
  produced a doubled `module C`. Requiring the declaration node's constant path
  to be a `ConstantPathNode` fixes that.

## Implementation

At the nested class/module emission site: when the declaration's constant path is
qualified and the class's `enclosing_class` names a different module than the
one being emitted, the body is opened as `module <leaf of the enclosing name>`
inside the current module (a reopening, legal in Crystal) and closed after —
so the declaration lands at the same Crystal path every use spells.

## Result

Manifest delta is 2 programs:

```
test_nested_class_inherits_outer_same_name BUILDFAIL -> PASS   (byte-identical)
test_module_relative_constant_path         BUILDFAIL -> BUILDFAIL
```

No PASS regression, no new DIFF. Gate green (inventory unchanged -- the row
stays until the next full run -- ledger agree=107 refuse=19 diverge=2).

Known follow-up measured on a probe: a class declared `class D::Foo` inside
`module B` and then asked for `.name` renders `B::D::B__D__Foo` where Ruby says
`B::D::Foo` — the runtime `sp_demangle_class_name` strips only a prefix that
matches the PREVIOUS path segment, and here the mangled segment repeats the
whole prefix. That is a rendering-only gap of the same family (no corpus
program in this delta exercises it).

Expected at HEAD: **PASS 1,403**, DIFF 93 (3 fixable), BUILDFAIL **316**,
REFUSED 7,345.
