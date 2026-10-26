# 2026-10-26 — nil holes for call-bound arrays (zip block nil elements)

- Date: 2026-10-26 (driver iteration 13 / loop 54)
- Item: `test_zip_block_nil_elem` — the second nil-extension rung. Iteration 53
  covered literal arrays (`[1.5]`); this program also stores past the end of
  arrays bound from a call (`a = s.bytes`, `a = "ab".bytes`).
- Hypothesis: widen a call-bound array with a generic conversion
  (`sp_nilable(a : Array(T)) : Array(T?)`, `a.map { |x| x.as(T?) }`) instead of
  annotating a concrete element type, because Crystal's actual element type may
  be narrower than the analyzer's Ruby kind (String#bytes is `Array(UInt8)`,
  Ruby's bytes are Integers). The same nil-tolerant use scan then keeps the
  widening local.

## Probe

```crystal
def sp_nilable(a : Array(T)) : Array(T?) forall T
  a.map { |x| x.as(T?) }
end
a = sp_nilable("ab".bytes)          # Array(UInt8?)
sp_arr_gap_store(a, 3_i64, 1_i64)   # [97, 98, nil, 1]
```

`sp_arr_gap_store(a : Array(T?), i, v : T?)` still instantiates with
`T = UInt8`; the literal `1_i64` converts as it does for a plain
`Array(UInt8)#[]=`, and `p`/`zip`/`sp_zip_pad` all carry the nil arm.

## Change

1. `cr_scan_gap_arrays` now also marks a local whose only write is a non-literal
   **array-typed** expression when some `a[<literal k>] = v` has `k >= 1` (an
   unknown length may put k past the end). A literal array still needs
   `k > length`.
2. The binding for such a local emits `name = sp_nilable(<expr>)` (the helper is
   appended only when used, `g->uses_nilable`), keeping Crystal's own concrete
   element type and adding only the nil arm.
3. `cr_gap_read_ok` fixed: a read used as a **call argument** was only accepted
   for `p`/`puts`/`print`/`inspect`; `zip`/`zip?` (the partner array, exactly the
   nilable shape) now counts too. Without this, `b = [1.5]` was not widened even
   though its store proved the hole.

## Result

```
test_zip_block_nil_elem  DIFF -> PASS
```

Emission manifest (vs HEAD) changed for exactly three programs:

- `test_zip_block_nil_elem` — DIFF→PASS,
- `test_issue_2946` — PASS, re-run PASS,
- `test_nil_narrowing_flag_window` — BUILDFAIL, re-run BUILDFAIL.

Re-ran the iteration-53 programs with this change: `test_array_gap_is_nil` PASS,
`test_array_index_gap` BUILDFAIL, `test_int_array_foreign_values` BUILDFAIL —
unchanged. Expected corpus PASS: **890** (887 + `class_named` + `array_gap` +
`zip_block_nil_elem`).

## Still open

The nil-extension gradient's remaining rows are the underfill/masgn family
(`multi_assign_array_underfill`, `massign_underfill_nil`,
`test_loop_bounded_index_read`), which need per-binding nilability rather than a
per-literal proof; they stay parked in `BLOCKERS.md`. Bookkeeping at the next
clean full run: re-baseline to PASS 890, add the `gc_roots` oracle-drift row, and
remove the `array_gap_is_nil` structural row.
