# `min` on a union Time slot, and the hash-pair `min`/`max` (phase n278)

Item: `min` on a poly/union receiver must reach `Time#min` (the MINUTE), not an
enumerable minimum. Target `test/time_min_poly_slot`.

## What the program actually needs

The `.rb` prints eight lines (56, 15, 7, 1, "a", 1.5, [1, :a], 56) though the
handoff text quoted a shorter six-value list from an older copy. Building the
emitted program one line at a time showed three separate seams, not one:

1. `box[0].min` where `box = [t, "x"]`: receiver static type
   `(String | Time | Nil)`; `String` has no `min` in Crystal.
2. `box[0].hour`: same union, `String` has no `hour`.
3. `[{2 => :b, 1 => :a}, "x"][0].min`: emitted
   `([...][0]?).to_a.map { [k, v] }.min?` — `Array#min?` needs natively
   comparable elements, but the pair's element type is `Int64 | Symbol`.

## Measurements

* Crystal 1.19 overload resolution *does* split a closed union across specific
  overloads (`def f(x : String)` / `f(x : Time)` / `f(x : Nil)` / `f(x)`
  generic; a `String | Time` argument dispatches per member). Recorded because
  n256 had recorded the opposite.
* `Array(Int64 | Symbol)#min?` fails in `number.cr` (`Int64#>` on the Symbol
  member). `arr.sort { |a, b| sp_cmp_any(a, b) }.first?` answers Ruby's
  `[1, :a]` and `nil` on empty, and `sp_sort_any(x : Hash)` already IS that
  sort (used by `Hash#sort`).
* Simply casting `box[0]` to `Time` and renaming `min` fixes lines 1-2; the
  hash line then needs the pair comparator. Hand-patched before implementing.

## Change

1. `cr_fresh_literal_elem_ty` now allows a mixed-literal element read that
   selects a **TY_TIME** expression to carry the `.as(Time)` cast when it is a
   call receiver. `cr_map_type` has no TY_TIME case (Time slots are spelled by
   the Time helpers), so the cast type is stated in that function.
2. `cr_expr_is_time_elem` no longer returns early on a mixed literal: it falls
   through to ask `cr_fresh_literal_elem_ty` (the same decision that spells the
   cast), so `min` → `minute`, `to_i` → `to_unix`, etc. apply to such a read.
3. `cr_lit_hash_ty` accepts a **Symbol** value (`{2 => :b}` →
   `Hash(Int64, Symbol)`), so the selected hash literal read is cast too.
4. The hashish `min`/`max` arm emits `sp_sort_any(<recv>).first?` / `.last?`
   instead of `.to_a.map { [k, v] }.min?` / `.max?`: Ruby compares the pairs
   with `<=>` (`sp_cmp_any`), and sorting then taking the end is the same pair
   (Hash keys are unique) and `nil` on an empty hash. `uses_sort_any` and
   `uses_cmp_any` are set.

## Verification

* `test/time_min_poly_slot`: BUILDFAIL → **PASS**, byte-identical to CRuby.
* Emission manifest delta is exactly two programs:
  `test_time_min_poly_slot` and `test_issue_2935` (the only other corpus
  program that reaches the hashish min/max arm). A 2-program corpus run is 2
  PASS — the canary holds.
* `scripts/crystal_agent_gate.sh`: GATE green (agree=177, inventory clean, no
  new DIFF).

Expected HEAD after this step: 2,687 PASS / DIFF 38 / BUILDFAIL 125 /
REFUSED 6,307 (2,852 emitted). The adopted baseline is still the 2,682 run
`20261205-013624`.

## Left for the next turn

The same hashish arm still emits `.to_a.map { [k, v] }.sort` for `Hash#sort`,
which fails to build for exactly the pair union this turn fixed for min/max
(`Hash(String, Int64)#sort` is the minimal reproduction). Routing it through
`sp_sort_any` is the same one-line change; the manifest delta and whether any
program moves BUILDFAIL→PASS is the measurement.
