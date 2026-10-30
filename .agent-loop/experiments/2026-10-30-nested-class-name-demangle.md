# Nested-class name rendering: the de-mangler (iteration 285)

## Hypothesis

Iteration 283 turned `test_qualified_class_ruby_name` into a DIFF: the emitter
flattens a nested class to one Crystal identifier (`Brainfuck::Array` is
declared `Brainfuck__Array` inside `module Brainfuck`), so every class NAME the
program prints is `Brainfuck::Brainfuck__Array` where Ruby answers
`Brainfuck::Array`. The three spellings the program uses are `self.class.name`
in an instance method, `name.to_s` in a `def self.` body, and
`Brainfuck::Array.name` on the constant.

## Design

A conditional helper recovers the Ruby path from the emitter's own flattening:
a segment that starts with `<previous segment>__` loses that prefix (a
top-level class has no `::`, so nothing changes; a legal Ruby name containing
`__` inside one segment is untouched).

```
def sp_demangle_class_name(n : String) : String
  ... split("::"), strip a `prev__` prefix per segment, join("::")
end
```

It is used in `sp_class_of_exc` (the rendered `.class` shim) and by two new
arms: `.name`/`.to_s`/`.inspect` on a CONSTANT whose type is `TY_CLASS`, and a
bare `name` inside a `def self.` body. Both check the class's own singleton
method first (`comp_cmethod_in_chain`), because `def self.name` must win as it
does in Ruby — `test_issue_3285_singleton_name_override` (a baselined PASS)
defines exactly that, and an unguarded arm turned `Foo.name` into `"Foo"`
instead of the custom `"custom"`.

## Result

Measured over the 78 programs whose emission changed (the shim text plus the two
new arms):

```
DIFF -> PASS  test_qualified_class_ruby_name
```

(`test_error_protocol_edges`, `test_initialize_override_param_inference` and
`test_yield_value_per_site` also differ from the ADOPTED run, but they were
already converted by iteration 283; relative to HEAD they are unchanged.) No
PASS lost, notably not the singleton-override test. The 283 inventory row for
this program is no longer needed. Expected at HEAD: **PASS 1,165**, DIFF 56,
BUILDFAIL 317, REFUSED 6,399.
