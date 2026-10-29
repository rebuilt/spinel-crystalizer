# Object-array gap store: a named refusal instead of a runtime crash

Date: 2026-10-29 (iteration 239)
Frontier item: STATE "Next item" #0, the last of iteration 234's converted gaps —
`test_user_eq_on_nil_slot` (inventoried as the `nil-extension` DIFF) crashed with
`Index out of range` from Crystal's `Array#[]=`.

## Hypothesis

`a = [Tag.new(1)]; a[2] = Tag.new(4)` should behave like Ruby: pad the hole with
nil. The widening pre-pass (`cr_scan_gap_arrays`) already does exactly that for
scalar arrays (`[1] of Int64?` + `sp_arr_gap_store`). If it marked this local,
the store would grow and pad.

## Experiment 1 — why the pre-pass skips it

`cr_scan_gap_arrays` derives the element type from the node's type
(`comp_ntype` of the array literal), which for `[Tag.new(1)]` is
`TY_POLY_ARRAY` — `cr_array_elem_type` has no concrete element for it, so the
scan answers "not concrete" and gives up. The LOCAL, however, is typed
`TY_OBJ_ARRAY` (1000000 = `TY_OBJ_ARRAY_BASE + 0`, class `Tag`), and
`cr_array_elem_type` names `Tag` for it — so the information exists, one level
away from where the scan looks.

A second gate is the read test: every read of the local must tolerate nil
(`cr_gap_read_ok`). A `==`/`!=`/`===`/`nil?` read is nil-tolerant, and adding
that arm still left one read rejected: `case nil; when a[1]`, whose `[]` node
sits under a `WhenNode`'s arguments. Both pieces would be needed.

## Experiment 2 — the honest step instead

The local's element type cannot be widened with the current gates, and Crystal's
`[]=` raises rather than pads, so the emitted program compiled and then died at
run time (a DIFF, i.e. a hidden divergence the inventory had to record). The
scalar-array rule from iteration 227 — "a gap store the pre-pass did not mark is
a named refusal" — is extended to object arrays (`ty_is_obj_array`), excluding
PINNED (boxed) arrays, whose store already goes through `sp_arr_idx_store`
(which grows and pads).

## Result

The manifest delta is exactly one program: `test_user_eq_on_nil_slot` changes
from emitted-and-crashing to REFUSED with the line-anchored reason
"an Array store past the end (`a[i] = v` with i > the literal's length) whose
reads cannot carry the nil Ruby pads the gap with". Corpus run over it:
**DIFF → REFUSED**. No other program's emitted text changed, so nothing else can
move.

Expected at HEAD: **PASS 1,113**, DIFF 71, BUILDFAIL 338, REFUSED 6,415.

## Open thread (recorded, not landed)

The PASS version of this rung needs three small pieces together:
1. `cr_scan_gap_arrays` must fall back to the LOCAL's type when the literal's
   type is `TY_POLY_ARRAY` (probed: the local is `TY_OBJ_ARRAY` and names the
   class);
2. the declaration site must use that same type for `[...] of Tag?`;
3. `cr_gap_read_ok` needs the comparison (`==`/`!=`/`===`/`nil?`) and
   `case ... when a[i]` arms.
Until all three land, refusing is the honest answer. When it lands, the
inventory row for this program must be removed at the next adoption (it is
already stale at REFUSED).
