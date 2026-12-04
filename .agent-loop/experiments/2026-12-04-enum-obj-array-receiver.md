# 2026-12-04 — `__enum_*` passthrough on a monomorphic object array

## Hypothesis (the assigned item)

`cr_enum_passthrough` gates `drop_while`/`find_index`/`each_with_index` to
`ty_is_array` + Range, which excludes monomorphic object arrays
(`ty_is_obj_array`, `TY_OBJ_ARRAY_BASE + class_id`). An object array is still a
Crystal `Array(T)` whose block binds the element class directly, so the gate is
over-restrictive, and widening it should turn the `any?`/`all?`/`one?`/
`each_with_index`/`find_index`/`drop_while` bundles into PASSes.

## Measurement

The quantifier gate (`any?`/`all?`/`one?`) *already* included
`ty_is_obj_array` — only the three named gates were narrow. Instrumented the
table with a `SPINEL_CRYSTAL_ENUMDBG` print over all 435 corpus programs that
mention one of the six names; 14 call sites in 9 programs reach these names
with an object-array receiver:

```
test/builtins_take_drop_while.rb            take_while 1000000   (not in the table)
test/builtins_take_drop_while.rb            drop_while 1000000
test/comparable_eq_boxed.rb                 any?       1000000   (already gated)
test/issue_3144.rb                          all?       1000000   (already gated)
test/obj_array_nested_block.rb              each_with_index 1000003
test/object_array_element_receiver.rb       each_with_index 1000000
test/poly_array_break_no_setjmp.rb          any?/all?/none?/find/find_index/count 1000000
test/private_method_boxed_receiver.rb       any?       1000000   (already gated)
test/raise_only_method_value.rb             any?       1000000   (already gated)
test/sym_proc_block_lowered_on_tree.rb      each_with_index 1000003
```

Widening the three gates changed exactly ONE program's status:
`test_object_array_element_receiver` REFUSED→**DIFF**. Everything else refuses
on an unrelated earlier seam (`__enum_find`, block parameters, `select!`, `Set`,
`take_while` which is not in the table at all).

## Why the DIFF, and the second piece

The program's `@bodies.each_with_index { |b, i| b.step(@bodies, ...) }` binds
`b` to a `Body` element. The analyzer types that block parameter **POLY**, so
`cr_emit_call_special`'s `step` arms (`srt == TY_POLY`) claimed the call and
emitted `sp_step2(b, @bodies, ...)` — the `Range#step` helper — whose generic
arm raises `NoMethodError: undefined method 'step' for an instance of Body`.
Ruby calls the program's own `Body#step`.

Hand-patched emitted `.cr` with `b.step(@bodies, 0.01 * (i + 1))` instead:
builds and its four output lines are byte-identical to CRuby, so the only
defect is the arm claiming a receiver that has its own method.

## Fix

Both `step` arms gain `!cr_any_instance_method_named(g, name)`: a program
class's own instance `step` beats the builtin rewrite (the same rule iteration
27 established for the `length`→`size` rename; a top-level `def step` is
Object's private method and must NOT stand the arm down, which is why the
class-only predicate is used).

## Result

* `test_object_array_element_receiver` REFUSED→**PASS**, byte-identical.
* Emission delta: exactly that one program (`test/crystal_emission_manifest.txt`
  gains one row, 2,830 → 2,831 emitted).
* Targeted runs, 0 PASS regressions, 0 new DIFF:
  - the 113 corpus programs that call `.step` plus the 14 enum candidates
    (126 programs): no baselined status changed;
  - the manifest delta's program PASSes.
* Kept the `drop_while`/`find_index` widenings for consistency with the
  quantifiers even though no corpus program reaches them today (they are what
  the item names, and an object array is a Crystal `Array(T)`).

`flat_map`/`tally`/`partition` stay out of the rung, as the item said.
