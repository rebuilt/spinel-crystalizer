# 2026-10-31 — a getter over a poly ivar answers a boxed value (1 PASS)

## Hypothesis

`test_bundle_classd_51` ends with
`puts T_widen_int_obj_to_poly_Holder.new.poly.n`, where `@poly` is first `10`
then a `Box`, so the ivar is declared `@poly : SpValue`. At HEAD the program was
BUILDFAIL on `undefined method 'n' for SpValue`: the getter call `...poly` was
not recognised as a boxed VALUE, so `.n` was emitted raw. The per-class
`sp_box_send` arm for `Box` already emits `when "n" then sp_box(v.val.n())`, and
the zero-argument boxed dispatch arm (`sp_send_any`) exists, so only the
receiver fact was missing.

## Change

`cr_getter_answers_boxed_ivar`: a zero-argument call to a generated
`attr_reader` or a hand-written single-ivar getter, on a user-object receiver,
where that class's ivar is POLY and assigned in `initialize`. It walks the
emitted parent chain (a reader in an ancestor answers the same ivar) and
returns 1 from `cr_recv_boxed`, so `poly().n` takes the boxed dispatch path.

## Result

Manifest delta is 3 programs: `test_bundle_classd_51` BUILDFAIL→**PASS**
(byte-identical to CRuby, prints `5`), `test_if_ivar_generated_writer` keeps its
BUILDFAIL status with changed emission, and the baselined PASS
`test_user_class_aset_dispatch` stays PASS. No baselined PASS changed status;
no new DIFF. Agent gate green; ledger agree=107 refuse=19 diverge=2.

The other two `undefined method 'n' for SpValue` programs need a different
piece: `hash_one_class_value_unbox` assigns a boxed hash read into a local and
`hash_one_class_values_bounds` reads `@h.values[0].n`, both of which need the
one-class hash unbox at the slot/container-read seam, not the getter fact.

## Conclusion

Land it. Expected at HEAD: **PASS 1,342**, BUILDFAIL 347, REFUSED 7,363.
