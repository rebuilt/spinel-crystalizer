# 2026-10-26 — qualified class names: valid Crystal constants for mangled classes

- Date: 2026-10-26 (driver iteration 9 / loop 50)
- Item: `test_class_named_like_native_class` is a BUILDFAIL whose first error is
  `undefined constant Foo::_Foo__Mutex`. The analyzer qualifies a class that
  shares its Ruby name with another one as `<salt>_<path>__<Name>`
  (`qc_qualified_name`), and a leading underscore is not a legal Crystal
  constant, so the declaration itself does not parse.
- Hypothesis: the qualified name already encodes the Ruby path; spelling it as
  `Sp<name>` and, for a class written at top level, putting the path back in
  front (`class Foo::Sp_Foo__Mutex`) makes both the declaration and the
  `Foo::...` reads valid and identical.

## Probes

1. **Map the leading underscore to `Sp` at every site only.** The declaration
   became `class Sp_Foo__Mutex`, but the read is still `Foo::Sp_Foo__Mutex`
   ("undefined constant"). The analyzer keeps the Ruby path as the read's
   parent; the declaration has to live under it.
2. **Drop the parent for a mangled leaf** (emit the bare `Sp<name>` for
   `Foo::_Foo__Mutex`). This fixed the `Foo` case (a top-level path class) but
   broke `Bar::Mutex`, which the source spells as `module Bar; class Mutex` and
   the emitter writes nested inside `module Bar`: its declaration is
   `Bar::Sp_Bar__Mutex`, so the bare name is not at top level
   ("undefined constant Sp_Bar__Mutex"). So the prefix depends on where the
   class is *emitted*, not on the shape of the name.
3. **Probe**: Crystal accepts `class Foo::Bar` after `class Foo; end`
   (`crystal run` printed the method's value), so a path class can be declared
   under its path at the top level.

## Change

- `cr_class_type_name(qname, nested, out, cap)`: a qualified name with a
  leading underscore is spelled `Sp<qname>`; if it has a path part (segments
  before the last `__`) and the class is emitted at **top level**
  (`nested == 0`), the path is reproduced as a `::` prefix.
- `cr_emit_class` gained an emission-`depth` argument (0 from the top-level
  passes, `depth + 1` for the recursive nested-class call), so a class lexically
  inside a module keeps the bare mapped name — its enclosing module already
  provides the path.
- Applied at the class/module header, the generated `==` signature, `sp_box`,
  `sp_box_send`, the `ConstantPathNode` leaf, and a bare `ConstantReadNode`.

## Result

```
test_class_named_like_native_class  BUILDFAIL -> PASS
```

Emitted shape:

```crystal
class Foo::Sp_Foo__Mutex   # Ruby: class Foo::Mutex
...
module Bar
class Sp_Bar__Mutex        # Ruby: module Bar; class Mutex
...
puts(Foo::Sp_Foo__Mutex.new().hi())
puts(Bar::Sp_Bar__Mutex.new().hi())
```

The emission manifest changed for **exactly that one program** (no other
emitted program has a leading-underscore class name), so no baselined PASS can
move. M3: 380 → 379 expected.

## Conclusion

The qualified-name spelling is a pure naming fix: no representation change, no
new runtime. A future qualified *constant* (not class) written under two paths
would need the same treatment at its declaration site; none is emitted today.
