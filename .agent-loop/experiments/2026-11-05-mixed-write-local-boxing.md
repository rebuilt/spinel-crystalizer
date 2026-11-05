# A local with boxed and direct writes becomes one SpValue (1 BUILDFAIL→PASS)

Date: 2026-11-05 (iteration 728).

## Frontier item

`test_hash_one_class_value_unbox` (BUILDFAIL), the measured 727 item:
`it = Item.new(-1); it = h["k9"]; p it.n` emitted `it.n()` on
`(Item | SpValue)`.

## Finding that unblocked it

The analyzer types such a local POLY (not the object class), and
`CR_POLY_LOCALS` is 0, so a local is NOT boxed by its poly type: the emitted
Crystal type is the UNION of the written values (`Item | SpValue`), and the
typed call does not compile. The 727 plan (register after the writes, unbox the
read to the class) cannot work because the READ's analyzer type is POLY too — the
spvalue_locals read arm keys on an object type.

## Implemented

At the TOP of the `NK_LocalVariableWriteNode` statement arm (before the branches
that return early), the local's writes are scanned: when SOME write is a boxed
container read and EVERY other write is a direct value of ONE common object
class, the local is registered in `poly_elems` (calls on it dispatch) and in a
new `box_write_locals` set; every DIRECT write of such a local is then emitted as
`sp_box(value)`. The slot is one SpValue on both paths, so the dispatch seam sees
one type.

## Result

`test_hash_one_class_value_unbox` BUILDFAIL→**PASS**, byte-identical to CRuby
(the nested-loop sum, the missing-key nil reads, `it = Item.new(…)` then
`it = h["k9"]`, and the `each_value` totals). Manifest delta: exactly ONE
program. No PASS regressions, no new DIFF.

Gate: the full `crystal_agent_gate.sh` at `JOBS=12`.
