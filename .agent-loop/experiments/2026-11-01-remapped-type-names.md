# 2026-11-01 — stdlib-collision class names in type positions (3 PASS)

## Item

Three BUILDFAIL programs declared an ivar/local of a user class whose emitted
name is remapped (`class Box` is emitted as `Sp_Box` because `Box(T)` is a
Crystal stdlib generic). `cr_class_type_name` did the remapping at class
headers, parents and `is_a?` type positions, but `cr_map_type` and
`cr_array_elem_type` wrote the RAW `g->c->classes[cid].name`:

```
@box : Box          # -> can't declare variable of generic non-instantiated type Box(T)
```

## Change

`cr_map_type` (object and object-array cases) and `cr_array_elem_type` (object
element and object-array element) spell a user class through
`cr_class_type_name`, so the same `Sp_`-prefixed / qualified name is used
everywhere. A class not remapped is unchanged (cr_class_type_name returns its
name).

## Result

Manifest delta is 7 programs, all BUILDFAIL at baseline:
`test_case_when_class_scalar_predicate`, `test_map_obj_array_poly_field` and
`test_setter_value_nil_int_param_returned` BUILDFAIL→**PASS**;
`test_nil_answer_user_object`, `test_poly_each_receiver_gc_root`,
`test_setter_value_temp_many_inlines` (now on a `Nil` arithmetic seam) and
`test_user_join_on_block_param` keep BUILDFAIL with changed emission. No
baselined PASS was in the set, so no PASS regression; no new DIFF. Agent gate
green; ledger agree=107 refuse=19 diverge=2.

## Conclusion

Land it. Expected at HEAD: **PASS 1,370**, BUILDFAIL 335, REFUSED 7,347.
