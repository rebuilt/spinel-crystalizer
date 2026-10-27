# 2026-10-27 — the boxed-ivar relaxation lands (+13 PASS)

Iterations 122–126. The rung: the largest refusal family, "an instance variable
with a poly/unknown type" (756 programs). The boxed path (`@x : SpValue`) existed
but demanded `!has_init`.

## What was needed to make it landable

1. Drop `!has_init` (the import is boxing writes/reads, not the initializer).
2. Keep two unsafe READ shapes refused, or the change turns honest refusals into
   wrong answers:
   - a boxed ivar as the SUBJECT of a `case` (`case_when_value_constant`: every
     arm fell through, printing `unknown`);
   - a boxed value as the ARGUMENT of a `String`-array equality scan
     (`str_array_include_nil_arg`: `include?` answered false).
   Both are now refused by name inside `cr_ivar_reads_safe` / the call emitter.

## Result (whole-manifest sweep of everything the change moves)

```
25 programs move:  13 REFUSED -> PASS   0 PASS regressions   0 new DIFFs
                   12 REFUSED -> BUILDFAIL
```

Gains: `array_join_poly_separator`, `bundle_class_15`,
`case_when_qualified_class`, `class_method_self_is_no_escape`,
`const_get_literal_escapes_one_class`, `exception_nonstring_message_typed`,
`isa_guarded_return_narrow`, `issue224_bare_new_inherited`, `ivar_polymorphic`,
`nil_typed_call_equality`, `poly_gc`, `user_class_aset_dispatch`,
`void_value_hash_store_nil`.

## Known cost, recorded

The 12 REFUSED→BUILDFAIL conversions (`bundle_classd_19/46`,
`implicit_alloc_site_holder_{poly_array,shared_method,specialization}`,
`ivar_recv_before_boxed_index_{hash_block,user_brackets}`,
`poly_hash_index_dispatch`, `poly_to_s_base_user_to_s`,
`strbuf_object_return_boxed`, `bare_call_subclass_reader_over_inherited_def`,
`merge_block_value_setup_per_pair`) are boxed values reaching a concrete
operation or an initialize that does not assign the boxed ivar. The
per-operator read-safety table removes two of them but over-refuses the two
earlier canaries; the next attempt needs a per-program predicate.

Trade recorded: M1 952 → 965 expected, M3 302 → 314 expected.
