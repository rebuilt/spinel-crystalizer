# 2026-11-03 — `.class` on a BUILTIN module answers Module (1 DIFF→PASS)

## Item

`test_class_named_like_builtin_module_path` differed on one line:

```ruby
class Foo; end
class Foo::Comparable; end
puts Comparable.class        # CRuby Module, emitted Class
```

A USER module already rendered Module (`comp_class_is_module` in the `.class`
arm), but a BUILTIN module constant (`Comparable`) fell through to
`sp_class_of_exc(Comparable)`, whose `sp_ruby_class_name` is
`Comparable.class.name` — Crystal spells a module's metaclass "Class".

## Landed

A `cr_builtin_module_name` table of the names that are modules in BOTH languages
— `Comparable`, `Enumerable`, `Math`, `GC`, `Process`, `Signal` (each verified to
compile in a value position) — answers `SpClassName.new("Module")` for a
`.class` on such a constant, exactly as the user-module arm already does. A
user class of the same name still wins (`comp_class_index` runs first).

Names that are Ruby modules but NOT Crystal identifiers (`Kernel`, `FileTest`,
`Marshal`, ...) are deliberately left out: they do not build in a value position
today, and answering Module there would be an unmeasured change.

## Measured

Manifest delta is exactly ONE program. Through the corpus harness it goes
**DIFF→PASS** (byte-identical to CRuby), and the three co-checked
class-rendering programs keep their verdicts (`class_in_collection` and
`root_constant_shadowed_by_module` still DIFF, `class_paren_superclass` still
PASS). Its inventory row is owed to the next adoption.
