# 2026-11-01 — Time#getgm is #utc under another name (1 PASS)

## Item

`test_time_predicates_getgm`: `t.getgm` failed (`undefined method 'getgm' for
Time`). Ruby's `getgm`/`getutc` answer a new Time in UTC; Crystal spells that
`to_utc`. The same program's predicates and `eql?` already translated.

## Change

The zero-argument Time zone-conversion arm also covers `getgm` and `getutc`,
both emitting `.to_utc` (the in-place `gmtime` stays refused by the receiver
table, since Crystal's Time is immutable).

## Result

Manifest delta is exactly 1 program: `test_time_predicates_getgm`
BUILDFAIL→**PASS**, byte-identical to CRuby (`2026` and the predicate lines). No
other emission moved, so no baselined PASS could regress; no new DIFF. Agent
gate green; ledger agree=107 refuse=19 diverge=2.

## Conclusion

Land it. Expected at HEAD: **PASS 1,379**, BUILDFAIL 326, REFUSED 7,347.
