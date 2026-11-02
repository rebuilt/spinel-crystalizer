# A reopened declaring module may be a CLASS

Date: 2026-11-01 (iteration 467). Frontier: `test_module_relative_constant_path`,
the co-case iteration 466 left on BUILDFAIL.

## Question

```ruby
module M
  class A; end
  class A::B            # M::A::B
    def value = 10
  end
  module N; end
  module N::P           # M::N::P
    class C; def value = 30; end
  end
end
```

Iteration 466 emits a qualified declaration inside a reopening of its declaring
type. Here `A::B`'s declaring type is the CLASS `A`, and the wrap emitted
`module A` — Crystal rejects it: `A is not a module, it's a class`.

## Measurement

The class table records whether the enclosing type is a module
(`comp_class_is_module`), and `class A::B` inside `module M` declares a class
whose enclosing is `A` (a class) while `module N::P`'s enclosing is `N` (a
module). So the reopening keyword must follow the enclosing type, not the
declaration being emitted.

## Implementation

The wrap now writes `%s %s` with the keyword chosen by
`comp_class_is_module(&classes[enc])` — `class` for a class, `module` for a
module.

## Result

Manifest delta is exactly 1 program: `test_module_relative_constant_path`
BUILDFAIL→**PASS**, byte-identical to CRuby (`10` and `30`). No PASS regression,
no new DIFF. Gate green (inventory unchanged -- the row stays until the next
full run -- ledger agree=107 refuse=19 diverge=2).

Expected at HEAD: **PASS 1,404**, DIFF 93 (3 fixable), BUILDFAIL **315**,
REFUSED 7,345.
