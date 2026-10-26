# 2026-10-25 — `loop_bounded_index_read` is nil-extension + per-binding nil

- Date: 2026-10-25 (iteration 34)
- Corpus key: `test_loop_bounded_index_read` (core-semantics / fixable)
- Hypothesis: the crash is only the `g[k + 3] = v` gap store, so an
  append-at-size store helper would finish the program.
- Cheapest discriminating test: two prototypes, each built and run against the
  target.

## Evidence

1. **Store at length.** `g = [1,2,3]; g[k+3] = k*10` writes at exactly
   `length` each turn (Ruby appends; the expected array has no nils:
   `[1, 2, 3, 0, 10, 20, 30]`). Crystal's `[]=` raises at `index == size`.
   A prototype `sp_aset_grow` (append when `i == a.size`, native otherwise)
   fixed that line: the run then matched up to `170` (`p lt, lnil`).
2. **Read at length.** The next crash is `v = late[r]` with `r == late.size`
   (Ruby answers nil, the test counts it). The emitter's nil-use tally can
   declare `v : Int64?` and read `[]?` — but the tally is keyed by NAME over the
   whole top-level scope, and the same `v` is reused in another loop
   (`v = nx[m]; ns += v`) where no nil test dominates. The union type then makes
   that read fail to build. An enhanced scan (treating both branches of
   `if v.nil?` as safe) was prototyped and does not help, because the
   all-or-nothing per-name decision still sees the other loop's read.

## Conclusion: reclassify structural, park in BLOCKERS

Reverted both prototypes. The row is now `nil-extension / structural`: it needs
per-binding (flow-sensitive) nilability plus nil-extension array elements, the
same rung as `test_int_elem_operand_order` / `array_gap_is_nil`. `BLOCKERS.md`
records the unblock and the subset to measure. No source changed.
