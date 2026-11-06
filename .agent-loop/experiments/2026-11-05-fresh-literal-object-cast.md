# A fresh mixed literal read at a constant index casts object elements too
(iteration 737, 2026-11-05)

## Item

STATE frontier #1, the value-identity half: the recorded union `[]`/`[]=`
seam on an object-or-int receiver (`boxed = [OtherContainer.new, 1].first;
boxed["k"] ||= +"Lin"`). Rather than build a per-kind index dispatch for an
opaque union, the receiver's static type can be narrowed where it is created.

## Measurement

`test_hash_each_store_beside_appending_aset` emitted

```crystal
boxed = [OtherContainer.new(), 1_i64][0_i64]
(__ixr_30 = boxed
 ... __ixr_30[__ixk_30] ...)     # undefined method '[]' for Int64 of (Int64 | OtherContainer)
```

`cr_fresh_literal_elem_ty` already casts a fresh mixed-literal read at a
constant, in-range index to the selected element's type, but gated it to
`cr_is_scalar_elem`, so an object element got no cast and the local kept the
array's union type.

## Change

The cast gate now also admits a user OBJECT element (`ty_is_object`). The
index is proven in range, so the read answers exactly that element and the
cast is exact; the local then has the concrete class its bracket read/write
answers. Emission only: no runtime helper, no new refusal.

## Result

Manifest delta 15 programs (every fresh mixed literal with an object element
read at a constant index). All 15 re-ran: 6 PASS held, 9 kept their BUILDFAIL,
and the only transition is `test_hash_each_store_beside_appending_aset`
**BUILDFAIL→PASS**, byte-identical to CRuby. No PASS regression, no new DIFF.
Gate green (manifest PASS, inventory PASS at 32 rows with the stale `display`
row, ledger agree=108 refuse=19 diverge=2). Counts at HEAD expected: **PASS
1,638 / DIFF 31 / EXITDIFF 2 / BUILDFAIL 259 / REFUSED 7,229**.
