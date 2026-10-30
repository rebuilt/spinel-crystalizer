# Bare `Array.new`/`Hash.new` in a typed global slot (iteration 266)

## Question

After iteration 265 seven global programs still fail. Two probes:

1. `$g = +"g"` writes an `SpStr` into a `String?` slot
   (`test_string_lent_global_rebound`, `test_string_yield_poly_param_global`).
   Would making the slot boxed (poly) carry the handle so an append through a
   call or block is visible in the global?
2. `$wifis = Hash.new` in `test_issue_3205` writes the boxed empty-hash fallback
   (`Hash(SpValue, SpValue).new`) into a slot the analyzer typed
   `Hash(String, String)?`. Would emitting the slot's own spelling fix it?

## Probe 1: disproved

A poly slot does make the write legal, but the two programs then stop on the
poly boundary: `gr2($g)` passes an `SpValue` to a parameter typed
`(SpStr | String)` (`expected argument #1 to 'gr2' to be (SpStr | String), not
SpValue`), and `q << "!"` on a block parameter bound from a yielded boxed value
does not reach the boxed shovel arm (`undefined method '<<' for SpValue`). Both
need the `CR_POLY_BOXED` / `CR_POLY_DISPATCH` boundary rung, so the change was
reverted; the note is in `STATE.md` item 25.

## Probe 2: landed

The empty-container write arm (iteration 265) covered `{}`/`[]` literals but not
a bare `Hash.new`/`Array.new` call, which emits the same boxed fallback. The arm
now recognises a no-argument `new` on the `Array`/`Hash` constant and emits the
slot's spelling, so `$wifis = Hash.new` is `Hash(String, String).new` and the
subsequent `$wifis["test"] = "value"` fits.

## Measurement

Manifest delta is exactly one program. `test_issue_3205` is BUILDFAIL→PASS. A
targeted run over all 16 global programs reports 9 PASS and 7 BUILDFAIL, no
DIFF, no baselined PASS lost.

Expected at HEAD: **PASS 1,135**, DIFF 64, BUILDFAIL 314, REFUSED 6,424.
