# 2026-10-27 — an Int64 ivar fed a Crystal Int32 size

Item: `test_bundle_classd_46` (`instance variable '@len' … must be Int64, not
Int32`) — one of the boxed-ivar landing's follow-ups.

## Measurement

`@len = s.size` — the analyzer types the ivar Int64 (Crystal `Int64`), while
Crystal's `String#size`/`Array#size`/`String#bytesize` answer `Int32`. The write
therefore does not compile.

## Change

An ivar write whose slot is Int64/BIGINT and whose value is a zero-argument
`size`/`length`/`bytesize` call appends `.to_i64` (the same widening the runtime's
helpers do internally). Nothing else about ivar writes changes.

## Result

- `test_bundle_classd_46`: REFUSED → PASS.
- `test_bundle_classd_14`: BUILDFAIL → PASS (bonus).
- Manifest changed for exactly 3 programs (`issue229_uncalled_cls_method` stays
  PASS). Gate green.
