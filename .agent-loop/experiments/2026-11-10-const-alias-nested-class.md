# 2026-11-10 — a constant alias to a NESTED class as a receiver

Item: M3, iteration 858. Frontier: the `undefined constant` cluster of the
BUILDFAIL survey (`Util`, `N`, `Receipt`, `Point::Marker`).

## Measured shape

```ruby
module M
  class N
    def self.foo = 42
  end
end
A = M::N
p A.foo           # emitted `p(N.foo())` -> undefined constant N
```

The analyzer's `rewrite_const_alias_receivers` (src/analyze.c, `ask_const_alias_name`)
renames the alias receiver to the underlying class's registered NAME, which for a
nested class is its LEAF (`N`). At top level the leaf names nothing, so
`A.foo` / `B.greet` did not build. `Outer::OC.five` (`OC = Util` inside
`module Outer`) kept the parent, so only the plain-constant form was broken.

## Change

The emitter's `NK_ConstantReadNode` arm already spelled a collision-renamed
nested class by its whole emitted path (`strstr(n, "__")` + `enclosing_class`).
The `__` requirement is dropped: any user class read by a leaf name that has an
`enclosing_class` is emitted as its emitted full path (`Outer::Util`,
`M::N`). Inside the enclosing body that path is still correct Crystal, and at
top level it is the only spelling that resolves.

## Result

- `test_const_alias_method_call` BUILDFAIL→**PASS** (42 / 11 / hi / done).
- `test_const_alias_path_receiver` BUILDFAIL→**PASS** (`Outer::OC.five`,
  the aliased class methods, `X.five`).
- Manifest delta 9 programs; the other 7 were re-run through the corpus
  harness: 5 held PASS, 2 held BUILDFAIL. No PASS regression, no new DIFF.

The two remaining `undefined constant` programs are different shapes and were
not touched: `class Object::Receipt` inside `module Shop` (a compact path whose
first segment is `Object`) and `class Point::Marker` where `Point = Class.new`.

Counts at HEAD: PASS **1,775**, DIFF 32, EXITDIFF 2, BUILDFAIL **194**, REFUSED
**7,156** (9,159 programs).
