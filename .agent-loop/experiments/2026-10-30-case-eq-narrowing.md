# `Klass === x` narrows like `x.is_a?(Klass)` (iteration 331)

## Hypothesis

`undefined method 'size' for Nil` in `test_class_eqq_nullable_string`:

```ruby
def guard(s)
  unless String === s
    return :notstr
  end
  s.size
end
```

The emitter shipped `unless String.===(s)` — Crystal's `Class#===` answers the
same at run time, but a method call does not narrow, so `s` stayed `String?` and
`s.size` did not build. Ruby's `Klass === x` IS `x.is_a?(Klass)` (Module#===),
and Crystal narrows on `is_a?` in the negative branch, so the instance test in
the narrowing direction is exact and fixes the flow.

## Change

A `===` arm: when the receiver is a CONSTANT naming a definite class, emit
`(<operand>).is_a?(<class>)`. The class spelling comes from the same table the
`is_a?` arm uses (`Integer`→`Int`, `Float`→`Float64`, `NilClass`→`Nil`, …) plus
a user class through `cr_class_type_name`. Three Ruby module folds are handled
with the operand still evaluated once (the test counts side effects):
`Object`/`BasicObject`/`Kernel` → `(begin x; true end)`, `Numeric` →
`x.is_a?(Number)`, `Comparable` → `x.is_a?(Comparable)` for a non-array
operand (Crystal's Array answers true where Ruby's answers false, so an
array/hash operand keeps the old spelling). A user MODULE, a boxed operand and
a mutable-String receiver keep the old path (the `is_a?` arm's String case tests
String-or-SpStr).

## Result

Manifest delta is 6 programs (3 baselined PASS, 1 DIFF, 2 BUILDFAIL); a targeted
run over exactly those keeps all 3 PASSes and the DIFF, and
`test_module_case_eq_mixin` is BUILDFAIL→**PASS**. The other two stay BUILDFAIL
on their own next gaps (`@v = nil` on an ivar inferred `String` — the nilable-ivar
rung — and the nilable-container class tests). No new DIFF, no inventory change.
Expected at HEAD: **PASS 1,228**, DIFF 66, BUILDFAIL 336, REFUSED 6,307.
