# Object-array gap stores widen (the PASS version of iteration 239)

Date: 2026-10-29 (iteration 240)
Frontier item: the open thread recorded at iteration 239 — the three pieces a
PASS needs for `test_user_eq_on_nil_slot`, which iteration 239 refused.

## Hypothesis

`a = [Tag.new(1)]; a[2] = Tag.new(4)` should pad the hole with nil exactly as
the scalar path does (`[1] of Int64?` + `sp_arr_gap_store`). Three gates blocked
it; each was measured separately.

## Experiment 1 — the element type

Debug output showed the array LITERAL node is typed `TY_POLY_ARRAY` (22) while
the LOCAL is `TY_OBJ_ARRAY` (1000000 + class `Tag`). `cr_array_elem_type`
answers `Tag` for the local and nothing concrete for the node, and BOTH the
widening pre-pass (`cr_scan_gap_arrays`) and the declaration site read the node.
Fix: when the node has no concrete element, ask `cr_local_type` — the scan then
marks the local and the declaration emits `[Tag.new(1)] of Tag?`.

## Experiment 2 — which reads tolerate nil

With the store widened, the pre-pass still rejected the local. Each rejection
was printed with its parent chain:

- `a[1] == nil` / `!=` / `===` in value position: the `[]` node's parent is the
  comparison call — added to `cr_gap_read_ok`.
- `nil == a[1]`, and the `===` a `case ... when a[1]` lowers to: `a[1]` is an
  ARGUMENT of the comparison — added.
- `case ... when a[1]`: the `[]` node's parent is a `WhenNode` — added.

`a[1].v` (a method call on the element) stays unsafe, which is correct: the
element type must be concrete there.

## Experiment 3 — the nilable operand assertion

The program then built and crashed in `Holder#same?`: `@k == o` emitted
`@k.not_nil! == o` for an ivar declared `Tag?`. `cr_emit_operand_nn` asserts a
nilable operand because Ruby raises on a nil operand — true for the ORDERING
operators, false for equality: `nil == x` is false, and a nil array hole is
exactly such an operand. `==`, `!=` and `===` now emit their operands without
the assertion (the literal-nil `cmp_nil` shape was already exempt; it is now
general). Ordering operators keep it. This is also why the widened array could
be printed at all: every read of the hole is an equality or a `when`.

## Result

The manifest delta is three programs: two CHANGED (`test_hash_eq_empty_literal`,
already BUILDFAIL, and `test_matchdata_index_eq`, PASS and still PASS) and one
NEW-EMIT (`test_user_eq_on_nil_slot`). Measured over the three:
**DIFF → PASS** (`test_user_eq_on_nil_slot`), 0 PASS lost, no new DIFF.

Expected at HEAD: **PASS 1,114**, DIFF 71, BUILDFAIL 338, REFUSED 6,414. The
`test_user_eq_on_nil_slot` inventory row is now stale and must be removed at the
next adoption.
