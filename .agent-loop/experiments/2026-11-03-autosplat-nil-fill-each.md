# 2026-11-03 — auto-splat nil-fill for `each` over pairs, via the nil-use analysis (2 DIFF→PASS)

Iteration 567 measured the auto-splat nil-fill as blocked: making the splat
parameters nilable fixed the target but regressed 22 window-row programs.

## What changed

Two pieces, each measured:

1. `cr_gap_read_ok` now accepts an array-literal element read when the literal is
   STORED as a value — an argument of `<<`/`push`/`concat`/`unshift`/`insert`.
   `out << [a, b, c]` is a legal nil carrier (Ruby's array holds nil), so the
   parameter may stay nilable there.
2. `slice_row` (the `sp_masgn_at` nil-filling destructure) is taken by a `splat`
   row whose method is **`each`** — the pair row measured here — in addition to
   the existing `each_slice` rule.

## Measured

- All `splat` rows (the iteration-567 variant) still regress 7 programs
  (`each_cons`/window bodies: `Int64#+` given `Int64 | Nil`), so the gate stays on
  `each`.
- With `each` only: `test_block_autosplat` becomes byte-identical to CRuby
  (`[[\"p\", 1, nil]]`, the poly `describe` row and the Hash pair row all agree),
  and the manifest delta is 10 programs with **2 DIFF→PASS** —
  `test_block_autosplat` and `test_nested_table_iter` — and **0 regressions**.
