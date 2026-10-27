# 2026-10-27 — name-spelling rungs: `filter` and a class named `Value`

Two name-mapping fixes, both pure spelling (no semantics change).

## 1. `filter` / `filter!` → `select` / `select!`

Ruby's `filter` is an alias of `select` on Array/Hash/Set; Crystal has no
`filter`. `cr_translate_name` now renames it, unless a user class defines one
(`cr_user_method_ok`). Measured: `test_issue_2930` moved past its first error to
the next one (a 2-param block over a poly receiver, a separate seam), and
`test_poly_blockless_map_enum` to the blockless-Enumerator seam. Neither
completes, but the emitted program is no longer calling a method that does not
exist.

## 2. A user class named `Value`

`test_object_truthy` emits `class Value`, and Crystal 1.21 has a stdlib `Value`
struct: `Error: Value is not a class, it's a struct` (`crystal eval 'p Value'`
prints `Value`). `cr_class_type_name` now spells the user class `Sp_Value`
(the `_`-prefixed convention), and the ConstantRead site that emits a class
reference consults the same function, so `Value.new` follows the declaration.

## Result

- `test_object_truthy`: BUILDFAIL → PASS.
- `test_block_value_cond_boxed`: BUILDFAIL → PASS (same collision, not the
  target).
- Manifest changed for 6 programs; all re-run: 2 PASS, 4 BUILDFAIL, with exactly
  two status changes, both gains. `test_issue_2930`, `test_poly_blockless_map_enum`,
  `test_boxed_range_iterators` and `test_inherited_cmethod_self_call_override`
  keep BUILDFAIL on their next error.
- Gate green.
