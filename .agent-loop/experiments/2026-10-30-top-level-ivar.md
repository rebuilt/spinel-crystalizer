# A top-level instance variable in a free function is refused by name (iteration 329)

## Finding

Two BUILDFAILs emitted invalid Crystal:

```
In …/test_poly_string_char_index.cr:1694:6
 1694 | if @c
Error: can't use instance variables at the top level
```

`cr_refuse_ivar_context` already named "a top-level instance variable", but only
for the TOP-LEVEL scope (`sc == &scopes[0] && !g->cur_meth`). Ruby's top-level
`def` is a private method on `Object`, so an `@x` inside one is still main's
ivar — and Crystal cannot host it either. The predicate's real condition is the
FREE-FUNCTION scope (`class_id == -1`), which covers both spellings.

## Change

`cr_refuse_ivar_context` refuses any ivar whose enclosing scope has
`class_id == -1` (top-level code and top-level methods alike) with the existing
message. Both the read and the write arms already call it.

## Result

Manifest delta: exactly two programs, both `NOW-REFUSED` —
`test_bundle_misc_c_34` and `test_poly_string_char_index`. No other program
re-emits (no baselined PASS is affected; a Crystal top-level ivar could never
have built). BUILDFAIL 341→339, REFUSED 6,305→6,307, PASS unchanged. This is the
M3 contract's "refused by name at the Ruby line" conversion.

Mapping the slot onto a global (main's ivars are process-wide) would be the
PASS-producing version, but the read/write sites span the whole ivar surface
(`@c = s`, `if @c`, compound writes) and the top-level methods' callers, so it is
a rung of its own; the honest refusal is the cheap step.
