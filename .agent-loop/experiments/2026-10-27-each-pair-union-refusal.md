# 2026-10-27 — `each_pair` on an unknown receiver is refused by name

Item: the blockless `r.each_pair()` emission found in iteration 106.

## Measurement

`def pairs(r) = r.each_pair` has a POLY receiver; the value is a Hash or a user
class (here `Req`), and the two arms spell the method differently — Crystal's
Hash has `each`, the user class has `each_pair`. `cr_translate_name` only
renames a *statically* Hash receiver, so the poly call emitted the raw name and
failed to build.

`test_poly_enumerator_iterate` is the same shape through a boxed Struct's
synthesized `each_pair`.

## Change

`cr_translate_name` now refuses `each_pair` on a receiver whose class is not
statically known when the program defines a method of that name, with the same
wording (and the same policy) as the `include?` refusal: no single Crystal name
resolves the union. A statically-Hash receiver still renames to `each`; a poly
receiver with no such method keeps its name (and its old build error).

## Result

- `test_hash_enum_boxed_cmethod_namesake` (line 17),
  `test_poly_enumerator_iterate` (line 13) and `test_boxed_struct_names`:
  BUILDFAIL → REFUSED.
- Manifest moves 3 programs from emitted to refused; all re-run REFUSED. No PASS
  regression. Gate green.
