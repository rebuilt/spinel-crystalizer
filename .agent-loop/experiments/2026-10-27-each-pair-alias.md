# 2026-10-27 — Hash#each_pair → each (alias), and where the namesake call hides

Item: the `undefined method 'each_pair' for Hash(…)` cluster
(`test_hash_enum_boxed_cmethod_namesake`, `test_poly_enumerator_iterate`).

## Measurement

Ruby's `Hash#each_pair` is an alias of `Hash#each` (block form yields key, value;
blockless form is the pair enumerator). Crystal spells it `each` only.

`cr_translate_name` now renames `each_pair` for a Hash or pinned-hash receiver.
The manifest shows the rename reaching exactly one program
(`test_poly_enumerator_iterate`), which stays BUILDFAIL on its next error
(`undefined method 'map' for Int64 (Hash::EntryIterator | Int64)`).

`test_hash_enum_boxed_cmethod_namesake` does NOT advance: its call is emitted by
the blockless-enumeration path, which writes the Ruby name directly
(`r.each_pair()` at the emitted line), so `cr_translate_name` never sees it.
That path is the place to fix next (it is the same seam as the blockless
Enumerator object).

## Result

- No PASS change; no regression. Manifest 1 program (BUILDFAIL → BUILDFAIL on a
  later seam). Gate green.
- The rename is kept because it is exact Ruby semantics for a Hash receiver; the
  remaining work is in the blockless path, not the rename table.
