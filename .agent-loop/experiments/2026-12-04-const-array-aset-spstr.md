# 2026-12-04 — a container value slot that receives an SpStr handle

## The assigned item: the Hash ivar (`test_hash_each_value_into_mutable_string_param`)

Measured. The handoff's two spellings
(`@h : Hash(String, String | SpStr)` and `Hash(String, String | SpStr).new`)
were applied to the emitted `.cr` by hand; the program then stops on a chain of
three unrelated seams, all of which are the long-parked emitted-union member
model:

1. `sp_hash_store_any(sp_nil_recv(other, "[]="), "x", SpStr.wrap("ab"))` is
   instantiated with the union member `Hash(String, Array(SpValue))`; its
   generic `else` arm `hh[k] = v` rejects the SpStr. There is no faithful arm:
   Ruby widens that hash in place, and a Crystal `Hash` has one value type.
2. `sp_nil_recv(other, "[]")["x"].<<("c")`: the read's emitted type includes
   `Array(SpValue)` beside the String/SpStr arms, so Crystal selects
   `Array(SpValue)#<<` and rejects the String argument. `cr_union_elem_recv`
   does not claim this site (its `<<` gate excludes a String argument).
3. `sp_nil_recv(other, "h").h()`: `other` is `Flashy | Hash(...)`, and the
   Hash member has no `h`; a faithful translation needs the per-member dispatch
   with a NoMethodError else arm.

`other = fetch_any(0)` is statically the hash arm's union even though the
literal argument always selects `Flashy`, so no single-slot widening reaches
it. The item is parked in BLOCKERS with this measurement; the emitted-union
member list is the unblock.

## What landed instead: the Array CONSTANT twin

`test_array_const_aset_reaches_no_user_aset` has the same root at a single
seam: `LAST = [""]` is emitted `Array(String)`, and `LAST[0] = s` (with
`remember(s : String | SpStr)`) is Ruby's shared-handle store. Hand-patching
the literal to `[""] of String | SpStr` produced stdout byte-identical to CRuby
(all three lines), so the slot is the only gap.

The rung: a new `cr_const_aset_widens(g, leaf, init)` (beside
`cr_const_push_widens`) scans a CONSTANT array literal's `[]=` stores for a
value `cr_scan_is_spstr`/`cr_value_is_spstr` answers for, and makes
`cr_recv_pin_kind` report the constant as the boxed carrier (1) so the const
declaration emits `[sp_box(e0), ...] of SpValue`, the store takes
`sp_arr_idx_store(..., sp_box(s))` and the element read keeps the handle.
Exactly the machinery `cr_const_push_widens` already used for a pushed foreign
element.

Result: `test_array_const_aset_reaches_no_user_aset` **BUILDFAIL→PASS**
byte-identically. The emission manifest delta is exactly that one program (all
other 9,158 emission hashes unchanged), so no other verdict can move. A
7-program const-array subset is 2 PASS / 5 REFUSED, the target the only
transition, 0 PASS regressions, 0 new DIFF. Gate green (agree=177).

## Dead end recorded

The same predicate applied to a CONSTANT HASH (`cr_const_hash_widens` for an
SpStr value) is corpus-dead: none of the 9 build logs carrying "not SpStr"
is a constant-hash store, so it buys no PASS. Not landed.
