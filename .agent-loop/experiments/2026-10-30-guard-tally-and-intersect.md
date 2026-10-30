# Three probes measured and reverted (iteration 298)

## 1. The `if x`-guarded read in the nil-use tally (neutral)

`test_array_literal_range_past_end`'s remaining DIFF is `x = a[rng]; p x&.size;
p x.size if x`: the read of `x` as a `.size` receiver is guarded by `if x`, but
the nil-use tally counted the *predicate* read itself as unsafe, keeping `x`
concrete. Adding the predicate read to the tally as safe (the truthiness read)
changed exactly one program's emission (`test_tuple_elem_local`) and left it a
BUILDFAIL, and the target still emitted `x = a[4..]` without the nilable
declaration (its tally shows 7 reads / 4 safe; the remaining unsafe read is in
the `&.` desugar, not the predicate). Reverted.

## 2. A guarded-read predicate helper (dead code)

A parent-chain helper answering "is this read inside the then-branch of an
`if x`?" was written and never wired (the scan already has
`cr_mark_narrowed_reads`). Reverted with (1).

## 3. `Array#intersect?` with eql? semantics (0 PASS)

Ruby's `intersect?` compares elements with `eql?` (2 and 2.0 differ), so the arm
emitted a `sp_arr_intersect` helper over `sp_eql`. Both target programs
(`test_poly_array_intersect`, `test_poly_array_set_eql`) then failed for
unrelated reasons: the first hits Crystal's parse trap (`end,` — a `case ... end`
receiver inside the helper's argument list needs parentheses, which was measured
as divergent in earlier iterations), the second needs `Array#difference` on a
union array. 0 PASS, 2 REFUSED→BUILDFAIL. Reverted.

## Result

No source change; the tree is unchanged at `6c987c5a7`, the emission manifest is
unchanged, and the counts hold at **PASS 1,197**, DIFF 57, BUILDFAIL 329,
REFUSED 6,356. The nil-boundary guard and the `intersect?` tail are parked with
their measurements.
