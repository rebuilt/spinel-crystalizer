# Translated names pass the allowlist gate (iteration 308)

## Finding

`Array#prepend` (Ruby's `unshift`) is translated in `cr_translate_name`, yet
`["x"].prepend("a")` was refused with `method 'prepend' is not in the Crystal
subset`. The allowlist gate in `cr_emit_call` runs *before* the translation, so
a name Crystal spells differently was refused when the Ruby spelling was not in
the allowlist — the translation was unreachable for exactly those names.

## Change

The gate computes the translated name first and asks the allowlist about the
CRYSTAL spelling (`translated` short-circuits the refusal). Every translation
that was reachable only through an allowlisted Ruby name now works for the rest.

## Result

Measured over the 2 programs whose emission changed:

```
REFUSED -> PASS  test_typed_unshift_arg_order   (Array#unshift/prepend arg order)
REFUSED -> PASS  test_hash_select_reject_integer_block_value
```

No other transition, no PASS lost; the ledger and the full gate are green.
Expected at HEAD: **PASS 1,206**, DIFF 57, BUILDFAIL 345, REFUSED 6,329.
