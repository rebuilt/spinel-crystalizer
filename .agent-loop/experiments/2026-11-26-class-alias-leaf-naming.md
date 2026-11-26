# 2026-11-26 — a constant ALIAS names a nested class by its leaf (phase n120)

## Hypothesis

`Cash = Support::Money` makes the analyzer rewrite every read of `Cash` to the
aliased class's own LEAF (`Money`). At top level that spells no constant the
emitted program declares (the class lives inside `module Support`), so the
build fails with `undefined constant Money`. Iteration 858 fixed the same class
of bug for a written PATH (`M::A`, `A = M::N`); the written ALIAS was left.

Prediction: the fold that still spells the type from the WRITTEN name is the
`Klass === x` narrowing fold (`cr_class_type_name(cn, 0, ...)`), while `is_a?`
and `instance_of?` already route their argument through the constant-read arm
that emits the class's own name.

## Probe

`/tmp/exp/alias2/p2.rb`:

```ruby
module Support
  class Money
    def initialize; @cents = 100; end
    def cents; @cents; end
  end
end
Cash = Support::Money
x = Support::Money.new
p(Cash === x)
p(x.is_a?(Cash))
p(x.instance_of?(Cash))
p(Cash.name)
p(x.is_a?(Support::Money))
p(Cash.ancestors.first)
```

HEAD (before the change): BUILDFAIL.

```
In /tmp/exp/alias2/p2.cr:1882:12
 1882 | p((x.is_a?(Money)))
                   ^---- Error: undefined constant Money
```

The rest of the file was already right: `p(x.is_a?(Support::Money))`,
`p((x.class == Support::Money))`, `p("Support::Money")` — confirming the
prediction that only the `===` fold spells from the written name.

## Fix

`cr_class_by_alias_leaf(g, leaf)` (src/codegen_crystal.c:15820): a bare leaf may
resolve to a nested class ONLY when a `ConstantWriteNode` in the program assigns
that class to some constant (its value is a `ConstantReadNode`/
`ConstantPathNode` that resolves to a class, matched by `class_ruby_name`), and
that class's Ruby name ends in the leaf. Two aliases pointing at two different
classes answer -1. The `===` fold asks it and, for a class it recognises, spells
`cr_emitted_class_name` instead of `cr_class_type_name(cn, 0, ...)`; the
constant-read arm, `instance_of?` and the `is_a?` module test take the same
lookup as a fallback after `comp_class_index` misses.

After the change the probe is byte-identical to CRuby:

```
true
true
true
"Support::Money"
true
Support::Money
```

## The trap that set the gate

The first version resolved a bare leaf to ANY nested class sharing it
(`cr_class_by_ruby_leaf`, no alias write required). That broke the baselined PASS
`test/namespaced_class_named_like_builtin_module.rb`: `module Reports; class
Math; end; end` made the bare builtin read `Math.sqrt(16)` emit
`Reports::Math.sqrt(16)`. `cr_is_builtin_class_name`/`cr_core_class_name` cannot
guard this — both answer "not a builtin" whenever a program class carries the
name, which is the opposite of what a bare top-level read needs. So the gate is
the ALIAS WRITE: `Math` was never aliased, `Money` was.

Same reasoning inside the `===` fold: `comp_class_index` matches the class table
by leaf, so `Math === o` with a declared `Reports::Math` resolves to that class;
the emitted-name spelling is used only when `cr_class_by_alias_leaf` returns
that same class index.

## Emission measurement

`bash scripts/crystal_emission_manifest.sh generate` after the final (narrowed)
code: **zero changed rows** — 9,159 programs, 2,423 emitted, 6,736 refused,
manifest byte-identical to the committed one. No corpus program aliases a class
constant, so this is a latent-divergence fix with no PASS move (the shape of
iterations 499, 558, 680, 734).

The over-broad first version showed exactly one manifest row
(`test_namespaced_class_named_like_builtin_module`), which is how the regression
was caught before any corpus run.

## Conclusion

Land the alias-write-gated leaf resolution. Expected corpus counts unchanged:
PASS 2,301 / DIFF 33 / EXITDIFF 2 / BUILDFAIL 87 / REFUSED 6,736.
