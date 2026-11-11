# M3: the element-wise rebox for `instance_variable_set` into a boxed carrier ivar (2026-11-11, iteration 915)

Item: the shape iteration 914 refused by name — an ivar Crystal declares as the
boxed carrier (`Array(SpValue)`) handed a concrete array through
`instance_variable_set`. The per-class writer's cast needs an `Array(SpValue)`,
and Crystal cannot cast between array element types ("can't cast Array(Int64) to
Array(SpValue)"), so iteration 914 refused instead of emitting.

## Measured first

```sh
# class C; attr_reader :a; def initialize = (@a = []); end
# c = C.new; c.instance_variable_set(:@a, [7]); p c.a
bin/spinel --target crystal prog.rb -S
# spinel: prog.rb:1: instance_variable_set into an ivar Crystal declares as a
#   boxed SpValue container (its elements would need an element-wise rebox)
ruby prog.rb   # [7]
```

The OPEN QUESTION from iteration 914 (a String-array slot + set refused as "an
instance variable with a poly/unknown type") is the same shape one step
earlier: `@a = ["x"]` gives the slot `TY_POLY_ARRAY` (a String array goes
through the share lift), and `cr_map_type` has no spelling for it, so the
declaration refused before the writer could.

## Two traps measured

1. `sp_unbox_as(val, Array(SpValue))` does NOT work for the carrier:
   `v.raw.as(SpBox).val` has the union of EVERY `SpBox(T)` instantiation in the
   program, and `.as(Array(SpValue))` then fails on an unrelated instantiation
   (`can't cast (Array(Int64) | C) to Array(SpValue)`, probed in isolation).
   The store must name the instantiation: `val.raw.as(SpBox(Array(SpValue))).val`.
2. The call site must box the converted value too:
   `sp_box(sp_boxed_arr(<expr>))`, not `sp_boxed_arr(<expr>)` — the writer's
   third argument is an `SpValue`.

## Landed

- `cr_ivar_set_targeted`: a poly-array ivar is declared as the boxed carrier
  (`Array(SpValue)`) exactly when an `instance_variable_set(:@x, ...)` in its
  own class targets it (the declaration, the write and the store all ask
  `cr_ivar_empty_pin`).
- The call site converts an ARRAY argument with `sp_box(sp_boxed_arr(...))`;
  a non-array argument is refused by name (it would leave stale elements).
- `cr_emit_carrier_store` boxes every plain array write into such a slot
  (statement AND value position — `def initialize = (@a = [3, 1])` reaches the
  value-position arm).
- The writer arm stores `val.raw.as(SpBox(Array(SpValue))).val`; the HASH
  carrier still refuses by name (no `sp_boxed_hash` helper exists).

## Measured result

CRuby-identical probes (all agreed): `@a = []` + set `[7]`; `b = @a + [nil]` +
set `b`; `@a = ["x"]` + set `["y"]`.

The general (ungated) carrier declaration was measured and NARROWED: over the
32 programs whose emission changed it gave 4 REFUSED→PASS, but also 4
REFUSED→DIFF (`test_array_eq_to_ary_operand`, `test_case_when_typed_eq_identity`,
`test_obj_array_literal_arg`, `test_rb_equal_identity_first`) — the boxed
array's `==`/`identity` surface is a later rung. With the `instance_variable_set`
gate those programs stay refused.

Final manifest delta is 5 programs (all re-run, no status change):
`test_array_set_ops_poly_operand`, `test_empty_array_local_arg_widen`,
`test_implicit_alloc_site_cache_helper_specialization`,
`test_typed_array_kept_by_ivar_into_boxed_param_store`,
`test_typed_array_kept_by_ivar_into_mutated_param` (3 baselined PASSes held, 2
BUILDFAILs held). All 96 `instance_variable_set` / `*ivar_set*` /
`*ivar*boxed*` programs were re-run: no transition beyond the three already
pending from iterations 909/913/914.

`test/ivar_set_array_widen.rb` now emits through BOTH refusals it used to hit
(the five poly-ivar declarations and the writer's carrier refusal) and stops on
ONE seam: `freeze if @a.size > 4` — `method 'freeze' is not available on this
receiver` (Crystal's Object has no `freeze`). `test/poly_ivar_set_frozen.rb`'s
next seam is the same frozen model plus its Struct partial constructor
(`FrozenError` is not a Crystal exception class either).
