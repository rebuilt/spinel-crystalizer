# A Struct element read from a literal-assigned local carries its own type

(iteration 763, 2026-11-06)

## Item

The union-member frontier's `Int64|Range#map` sibling, measured on
`test_poly_struct_long_class_name_aset` (`undefined method 'width' for
Hash(Int64, Int64) (compile-time type is (Hash(Int64, Int64) |
WidgetMeasurement))`).

## Measurement

`rows = [WidgetMeasurement.new(1, 2), {0 => 0}]`, then `rows[0].width`: the
local's emitted type is the array's element union, so a reader only one element
kind defines has no single receiver. The emitter already casts a fresh
INLINE mixed literal read (`[Obj.new, 1][0]`, iterations 755/758); a local whose
single write is a literal did not.

Widening to every user-object element measured FOUR gains
(`poly_append_reader_no_args`, `poly_binop_arm_fills_default`,
`poly_struct_long_class_name_aset`, `user_method_shared_builtin_name`) but also
NEWLY EXPOSED `test_poly_reader_box_key` as a DIFF (it builds for the first time
and its `node.name` boxed-reader arm answers differently, 150 vs 225, then dies
on `equal?`). A local's literal outlives its creation, so another name can
replace an element; the cast is only exact for what the emitter can see.

## Change

`cr_fresh_literal_elem_ty` resolves a local whose ONLY write is an ArrayNode
(`cr_local_literal_array`) and casts a constant-index read to the selected
element's type. Gated to:
- the local is never indexed-into or structurally mutated in the same scope
  (`[]=`, `<<`, `push`, `pop`, `delete`, `fill`, `map!`, `sort!`, ...), and
- the selected element is a STRUCT (`is_struct`), the measured reader case.
  A plain-class element stays uncast: the wider version exposed the DIFF above.

## Result

Manifest delta 2 programs, both re-run:
`test_poly_struct_long_class_name_aset` BUILDFAIL->**PASS**, byte-identical to
CRuby; `test_poly_append_reader_no_args` held BUILDFAIL. No PASS regression, no
new DIFF. Gate green (`JOBS=12`; manifest PASS, inventory PASS at 32 rows,
ledger agree=108 refuse=19 diverge=2).

Also measured this turn: `test_boxed_range_iterators` is a LATENT PASS at the
base commit. Counts at HEAD expected: **PASS 1,674 / DIFF 32 / EXITDIFF 2 /
BUILDFAIL 244 / REFUSED 7,208**.
