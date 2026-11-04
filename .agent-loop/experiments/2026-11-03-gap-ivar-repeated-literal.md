# 2026-11-03 (33) — the gap-ivar path learns `[x] * n` and an element-read arm, and the `||` right operand is nil-safe (1 DIFF→PASS)

Two pieces, both measured last turn by hand-patching the emitted program.

## A. The `||` right operand

`d = [3][ARGV.size]? || a` reads `a` on the right, where its value becomes the
expression's; when the whole expression is the value of a local whose reads are
all nil-safe (`d` is only printed), a nil there is legal. A post-pass over the
tally now marks that read safe (`cr_mark_or_right_reads`). It makes
`a : Int64? = [1_i64, 2_i64][ARGV.size() + 3_i64]?`, which the first part of
`test_or_default_never_nil` needs.

## B. The gap-ivar path for `[x] * n` and element reads

The emitter's nil-gap ivar model already declares `Array(T?)`, widens the
initialize literal and stores through `sp_arr_gap_store`; it could not reach
`@ram` for two measured reasons, both fixed here:

1. `cr_scan_gap_ivars` accepted only an `NK_ArrayNode` initialize value, and
   `@ram = [0] * 4` is a CALL. A one-element literal repeated by a literal count
   is now read as a literal array of that length (the count is the length; the
   element list is the one member, tracked separately so the SpStr test does not
   walk past it).
2. `cr_gap_read_ok` had no arm for an ELEMENT read of the ivar (`@ram[i]`, whose
   parent is the `[]` call), even when that call is consumed nil-tolerantly one
   level up. The arm recurses on the `[]` call so the existing rules
   (predicate/`&&`/`||` operand/return/print) apply to it.

`cr_emit_gap_literal` gained the matching initializer spelling,
`Array(T?).new(n) { x }`.

The element-read arm is gated to an IVAR read: applying it to locals as well
turned the baselined PASS `test_user_eq_on_nil_slot` into a named refusal
(measured — the local gap scan then saw a gap whose reads cannot carry nil).

## Result

`test_or_default_never_nil` is byte-identical to CRuby; `test_user_eq_on_nil_slot`
returns to PASS. The manifest delta is exactly `test_or_default_never_nil`
(one-program subset, PASS).

Counts at HEAD: PASS **1,525** expected, DIFF 49, BUILDFAIL 307. Owed at the next
adoption: REMOVE the `test_or_default_never_nil` row.
