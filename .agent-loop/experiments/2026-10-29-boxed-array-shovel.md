# A boxed Array(SpValue) appends in place through the shovel (iteration 271)

## Question

`test_empty_hash_int_key_narrowing` (the other `crash:hash-key` DIFF) stores an
empty array into a boxed hash (`h[5] = []`) and appends through the element
(`h[5] << "a"`). The element read is an `SpValue` holding an
`SpBox(Array(SpValue))`; `sp_shovel_boxed`'s fallback went to
`sp_scalar_send`, which knows no `<<` for a boxed array, so it raised
`undefined method '<<' for SpBox`.

## Probe

```sh
bin/spinel --target crystal test/empty_hash_int_key_narrowing.rb -S
#   sp_shovel_boxed((h[sp_box(5)]? || SpValue.new(nil)), sp_box("a"))
#   -> sp_scalar_send(SpBox(Array(SpValue)), "<<", ...)  # no arm
```

The box must append to the array IT CARRIES so the hash slot sees the append
(Ruby's shared container), so this cannot be a copy.

## Fix

`sp_shovel_boxed` grows an `SpBox` arm that narrows the carried value with a
`case` and appends in place when it is an `Array(SpValue)`; any other boxed value
keeps the scalar dispatch. A first cut wrote `r.val << x` behind an `&&`
condition, which does not narrow the method result -- it regressed
`test_strbuf_object_return_boxed` (`undefined method '<<' for
BoxedElementHolder`) -- so the `case av = r.val` form is required.

## Measurement

Manifest delta is 8 programs. A targeted run over exactly those reports
`test_empty_hash_int_key_narrowing` DIFF→PASS, `test_strbuf_object_return_boxed`
and `test_string_array_insert_element`/`test_string_returned_arg_stored_unaffected`
(baselined PASS) intact, the three string-global programs still PASS, and
`test_ivar_hash_literal_shared_string_values` still DIFF.

Expected at HEAD: **PASS 1,143**, DIFF 58, BUILDFAIL 313, REFUSED 6,423.
