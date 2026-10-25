# 2026-10-25 — `Class#<` on unrelated classes answers nil

- Date: 2026-10-25 (iteration 3)
- Corpus key / file: `test_class_ordering_unrelated_nil`
- Hypothesis: the Crystal emitter sends `<`/`<=`/`>`/`>=` on class constants
  straight to Crystal's `Class#<` family, which is two-valued (false for
  unrelated classes). Ruby's is three-valued: nil when neither class is an
  ancestor of the other. For two class constants the program defines, the
  relation is statically known in the analyzer's class graph, so the emitter can
  fold the answer to a Ruby literal (`true`/`false`/`nil`) and never widen a
  type.
- Cheapest discriminating test: emit/build/compare
  `test/class_ordering_unrelated_nil.rb`, then a hand-written probe covering
  proper-ancestor, reverse, same-class and unrelated pairs, plus the 291
  `test/class_*.rb` / `test/module_*.rb` files through `crystal_corpus.sh`
  (they include every PASS or REFUSED program that touches class values).

## Before

```ruby
p Dog < Cat      # Ruby: nil   Crystal backend: false
p Dog <= Cat     # nil                 false
p Cat > Dog      # nil                 false
p Cat >= Dog     # nil                 false
```

Crystal probe (same hierarchy):

```
Dog < Cat      -> false     Dog < Animal  -> true
Animal < Dog   -> false     Dog <= Dog    -> true
Dog <= Animal  -> true      Animal <= Dog -> false
```

Only the *unrelated* pair differs; ancestor/same-class answers already agree.

## Command

Change in `src/codegen_crystal.c` (`cr_emit_binop_call` + a small
`cr_class_ancestor` helper). When both operands are `ConstantReadNode`s naming
classes the program defines (def node is a `ClassNode`, not a module) and the
receiver's singleton does not define the operator itself
(`comp_cmethod_in_chain < 0`), compute:

- `<`: true if the receiver strictly descends from the argument; false if the
  argument descends from the receiver (including equality); nil otherwise.
- `<=`: true if the receiver descends from the argument (including equality);
  false if the argument descends from the receiver; nil otherwise.
- `>` / `>=`: the same with the operands swapped.

The answer is emitted as the literal `true`/`false`/`nil`. A literal needs no
widening, and Crystal accepts all three in a condition (nil is falsy), so the
fold is safe in every context. A class whose singleton defines `<` keeps the
call path (Ruby dispatches to that method).

## Result

- Target: DIFF → **PASS**; emitted `p(nil)` four times.
- Probe covering proper ancestor, reverse, same-class, unrelated, and a local
  class value: byte-identical to CRuby.
- 291-file `class_*`/`module_*` subset: **25 PASS, 2 DIFF, 10 BUILDFAIL, 254
  REFUSED**; join against the baseline shows exactly one transition
  (`test_class_ordering_unrelated_nil` DIFF→PASS) and **zero PASS regressions**.
- Emission manifest diff: exactly this one program.

## Conclusion: keep

The fold is narrow by construction: two literal user class constants, no
user-defined operator, no modules, builtin classes untouched (their class
indices have no `ClassNode`, so `Integer < String` keeps its existing, still
wrong-false emission — a separate gap, not this item).

## Follow-up

A nilable runtime helper could cover a class held in a variable
(`k = Dog; k < Cat`), but those programs (`class_ancestor_tests_dynamic`,
`class_value_ordering_user_operator`) are REFUSED for other reasons first and
would need the boolean-context story settled; the constant fold is the honest
slice for the fixable row.
