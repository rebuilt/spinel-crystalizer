# 2026-10-28 — the `eql?` guard leaves four programs one rung away

## What was measured

The last full run's BUILDFAIL logs name four programs that still hit
`undefined method 'eql?'` even after iteration 184 translated it:

| program | first error |
|---|---|
| `test_array_eql_strict` | `undefined method 'eql?' for Array(Int64)` |
| `test_array_eql_to_ary_operand` | same |
| `test_boxed_range_eql` | `undefined method 'eql?' for Int64 (Int64 \| Range(Int64, Int64))` |
| `test_boxed_range_eq_float_range` | same |

Cause: the arm keeps `equal?`'s guards (`srt != TY_POLY/TY_UNKNOWN`, no boxed
operand), but Crystal defines `eql?` on **nothing**, so a call through a
poly-typed parameter (`def e(a, b); a.eql?(b); end` — the emitted receiver is
concrete, the analyzer type is poly) never reaches the helper.

## What was tried

1. **Always translate** (`sp_eql` for every statically-resolved `eql?`) plus
   `a = a.raw if a.is_a?(SpValue)` unboxing in the helper: all four programs
   stop building failing and become **DIFF** — a REFUSED/BUILDFAIL→DIFF
   conversion, which is not landable.
2. **An Array arm in `sp_eql`** (size, then element-wise, class-strict):
   `test_array_eql_strict` then differs only on `uniq` — Ruby's `Array#uniq`
   compares with `eql?`+hash, so `[1.0, 1].uniq` keeps both, while Crystal's
   `uniq` uses `==` and keeps one. That needs an `sp_uniq_eql` helper.
3. `test_boxed_range_eql` still differs after both (lines 10–12: the pair
   ordering/count when a Range is read out of a mixed literal), a separate
   `Array#eql?` element-strictness issue in the boxed read.

## Conclusion

The rung is real but not turn-sized: `eql?` needs (a) always-translate with
SpValue unboxing, (b) an Array arm, (c) `uniq` with `eql?` semantics, and (d) the
boxed-mixed-literal Range read. Each piece is measured; none alone yields a PASS
without a DIFF. Reverted (`git checkout src/codegen_crystal.c`; `bin/spinel`
rebuilt). Counts unchanged: PASS 1,039 adopted (1,040 expected at HEAD), DIFF 71,
BUILDFAIL 319, REFUSED 6,509.
