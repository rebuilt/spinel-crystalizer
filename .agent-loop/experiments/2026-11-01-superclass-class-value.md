# `Klass.superclass` answered as a class value

Date: 2026-11-01 (iteration 462). Frontier: the survey tail's three
`undefined method 'superclass' for X.class` programs.

## Question

`p SomeClass.superclass` failed (`undefined method 'superclass' for X.class`):
a Crystal type has no `superclass`, although the chain is static — the class
header already spells the parent (`class Outer__H < B`,
`class Outer__J < Outer::Outer__B`).

CRuby renders the parent as a Class VALUE, `p` printing its name:
`Store::Promise::Complete.superclass` is `Store::Promise`,
`Outer::J.superclass` is `Outer::B`, and a class with no explicit parent answers
`Object`.

## Measurement

- `comp_class_index` resolves the constant (including a nested path) and
  `ClassInfo.parent` is the parent index; `cr_emitted_class_name` gives its
  emitted spelling (`Outer::Outer__B`), which the existing runtime
  `sp_demangle_class_name` turns into Ruby's `Outer::B` — so no new de-mangler
  is needed in C (a hand-written one was tried first and left the nested
  segment mangles; the runtime helper is the tested one).
- The value is answered through the class-value shim: `SpClassName.new(...)`,
  which renders exactly what `p` prints and compares equal for the refusal-free
  shapes.
- A COMPARISON of the result (`Named.superclass == Base`) needs a class value on
  BOTH sides, which the backend does not model (the right-hand constant stays a
  Crystal type). `test_class_new_without_block` is exactly that shape: with the
  arm firing there it went REFUSED→DIFF (wrong `false`), so a comparison parent
  keeps the old path and the program keeps its named refusal.
- `test_nested_class_inherits_outer_same_name` moves past `superclass` and stops
  on `ancestors` (a different class-value method), staying BUILDFAIL.

## Implementation

In `cr_emit_call_special`: `superclass` (no args, no block) on a constant that
names a user class without its own `superclass` singleton method, when the call
is NOT the operand of a comparison, emits
`SpClassName.new(sp_demangle_class_name("<emitted parent>"))` (or
`SpClassName.new("Object")` when the parent index is absent), setting
`uses_demangle_class`.

## Result

Manifest delta is 4 programs; the targeted run gives three gains and no
degradation:

```
test_class_superclass                    REFUSED   -> PASS
test_superclass_named_where_header_stands BUILDFAIL -> PASS
test_superclass_self_in_class_body        BUILDFAIL -> PASS
test_nested_class_inherits_outer_same_name BUILDFAIL -> BUILDFAIL (next: ancestors)
```

All three are byte-identical to CRuby. No PASS regression, no new DIFF. Gate
green (inventory unchanged -- the row stays until the next full run -- ledger
agree=107 refuse=19 diverge=2).

Expected at HEAD: **PASS 1,401**, DIFF 93 (3 fixable), BUILDFAIL **317**,
REFUSED **7,346**.
