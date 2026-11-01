# 2026-11-01 — a union element op split + a mutable-string array ivar (2 PASS)

## Items

`test_append_hash_literal_through_untyped_index` (and
`test_append_through_reader_reached_twice`): `folder = fetch_any(1)` is a
`Hash | Jar` union; `folder["devices"]` is `Array(SpValue) | String`, and
`<<` / `concat` on it emitted `sp_shovel_any` / a raw `.concat`, which Crystal
cannot resolve (the generic `(Array(T), v : T)` unifies its element with the
argument — measured in `experiments/2026-11-01-union-shovel.md`). The first
program then failed on a class's `@items = [+"x"]` ivar: the literal is
`Array(SpStr)` while the declaration said `Array(String)`.

## Changes

- `cr_union_elem_recv` recognises an index read of a POLY local (the union
  shape). `cr_emit_union_elem_op` splits the receiver at the call site with a
  `case`: the `Array(SpValue)` arm boxes (`<<`/`sp_concat_any`), a string-ish
  argument appends on the `SpStr` arm, and the immutable-String/nil/non-String
  append arms raise (TypeError / NoMethodError) at the use site. The receiver is
  evaluated once, then the argument in the taken arm only. Both `<<` and
  `concat` use it.
- `cr_ivar_spstr_array`: an ivar whose write in its class is an array literal
  of mutable SpStr elements is declared `Array(SpStr)` (the literal emits SpStr
  wrappers; the one-string mapping would spell `Array(String)` and reject them).

## Result

Manifest delta is 5 programs:
`test_append_hash_literal_through_untyped_index` and
`test_append_through_reader_reached_twice` BUILDFAIL→**PASS**;
`test_inner_container_alias_string_mutated` (baselined PASS) holds;
`test_hash_each_value_into_mutable_string_param` and `test_issue_3298` keep
BUILDFAIL with changed emission. No PASS regression; no new DIFF. Agent gate
green; ledger agree=107 refuse=19 diverge=2.

`test_hash_each_value_into_mutable_string_param` now stops on its
`Hash(String, String)#[]= SpStr` (the mutable-value hash is not tracked), the
next seam.

## Conclusion

Land it. Expected at HEAD: **PASS 1,375**, BUILDFAIL 330, REFUSED 7,347.
