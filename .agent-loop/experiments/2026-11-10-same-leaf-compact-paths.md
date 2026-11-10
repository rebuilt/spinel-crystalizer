# 2026-11-10 — same-leaf compact paths and flattened constant reads

Item: M3, iteration 863. Frontier: `test_compact_class_path_same_leaf` (the
same-leaf matrix of compact class headers).

## Measured shape

```ruby
module X; end
module Y; end
class X::Foo; LIM = 1; class Bar; … end; end
class Y::Foo; LIM = 2; class Bar; … end; end
p X::Foo.new.lim, Y::Foo.new.lim, X::Foo::LIM, Y::Foo::LIM
```

Three separate wrong spellings:

1. The constant read `X::Foo::LIM` (the analyzer rewrites the leaf to the
   flattened registered name `X__Foo__LIM`) was emitted as `Foo::X__Foo__LIM`:
   the compact-path resolution block looked the class up by its LEAF (`Foo`),
   found the *top-level* `Foo`, saw it is not under `X`, and substituted that
   class's own name.
2. A flattened CLASS leaf (`P__Foo` for the class declared under `module P`)
   was emitted as `P::P__Foo`: the whole-emitted-name block required
   `enclosing_class >= 0`, which a top-level flattening does not record.
3. `class Top::Foo` declared inside `module M` is emitted with the ABSOLUTE
   header `class ::Top::Foo` (iteration 860), and Crystal's constant lookup does
   NOT reach the enclosing `module M` through that absolute path (probed), so a
   bare `M__LIM` read inside the body named nothing.

## Change

- The compact-path block first asks whether the path really NAMES the class at
  `<parent>::<leaf>` (by the whole Ruby path, then the flattened `parent__leaf`
  spelling); only when it does not is the old leaf-based substitution used.
- A flattened class leaf is spelled by the class's own emitted name regardless
  of `enclosing_class`.
- `cr_const_owner_of` finds the type that declares a flattened constant and the
  `ConstantReadNode` arm spells `<owner>::<name>` — correct in a plain body too,
  and the only spelling that resolves inside an absolute type header.

## Result

- `test_compact_class_path_same_leaf` BUILDFAIL→**PASS** (the whole matrix:
  same-leaf constants, nested classes, reopenings, alias heads, `D::E::Foo`).
- `test_const_lookup_ancestors_on_collision` BUILDFAIL→**PASS** (same lookup
  family).
- `test_module_body_string_const_interp` and `test_root_constant_shadowed_by_module`
  held PASS.

Manifest delta is exactly those 4 programs. No PASS regression, no new DIFF.

Counts at HEAD: PASS **1,782**, DIFF 32, EXITDIFF 2, BUILDFAIL **187**, REFUSED
**7,156** (9,159 programs).
