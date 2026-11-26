# 2026-11-25 (iteration 81): the two `## NEXT` Item-A members are two-rung programs

Both programs the previous handoff named as Item A were measured at HEAD
(`a3593da23`) and neither is a one-rung fix. Recorded so the next turn does not
re-spend the measurement.

## test_share_stub_raise_target_handle (BUILDFAIL)

First build error: `expected argument #1 to 'Widget#code=' to be String, not
SpStr`.

1. Crystal PROBE (`/tmp/opencode/exp/n110/probe1.cr`, `probe2.cr`): a subclass
   may override a parent method with a NARROWER parameter type, and the parent's
   own body then dispatches to it (`b.save("s")` -> `b set s`). So the crash
   iteration 742 recorded is per-subclass instantiation, not an override check:
   widening the parameter is a legal spelling.
2. Hand-patch 1 (`w1.cr`): only `Widget#code=(v : String | SpStr)`. Builds, and
   prints `"w!"` / `"t"` where CRuby prints `"w!"` / `"t?"` — a DIFF, forbidden.
   The `@label` half is what is missing: `make_label` answers an SpStr and the
   label setter stores it BOXED (`@label = sp_box(v)` into `@label : SpValue?`),
   so the later `w.label << "?"` appends to a copy.
3. Hand-patch 2 (`w2.cr`): additionally `@label : String | SpStr?`,
   `label=(v : String | SpStr)` storing raw, `make_label` answering
   `SpStr.wrap("t")`. Byte-identical to CRuby.

Conclusion: the rung is the POLY ivar slot becoming a mutable-String slot — the
parked boxed-slot / mutable-String-identity model, not a setter-signature fix.
Leave it a BUILDFAIL at that seam.

## test_scan_subject_yield_in_block (BUILDFAIL)

First build error: `expected argument #1 to 'Array(String)#<<' to be String, not
SpStr` (`kept << w` where `w` is a yielded match). Its oracle is a RAISE: live
CRuby prints nothing on stdout and exits 1 with
`String#scan': string modified (RuntimeError)` because the block mutates the
subject (`text << "z"`) during the scan. So landing the carrier alone would give
a program that prints `["ab+", "cd+"]` and exits 0 where CRuby raises — a DIFF.
It needs both the `Array(String)#<<` boxed carrier AND Ruby's
`RuntimeError: string modified` mutation guard in the scan helper. Leave it a
BUILDFAIL at that seam.
