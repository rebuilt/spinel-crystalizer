# 2026-10-25 — M3 survey + scalar-RHS multiple assignment

- Date: 2026-10-25 (iteration 39)
- Survey: `scripts/crystal_buildfail_survey.sh .agent-loop/corpus/20261025-194611`
  (393 BUILDFAILs). Largest first-error cluster is only 5 programs, and it is
  not one cause: `undefined method '[]' for Int64` covers
  - `a, b, c = <scalar>` (Crystal indexes the scalar),
  - `a, b = <poly>` (runtime destructuring needed),
  - a runtime-helper type expression (`Enumerable.element_type(self)[0]` in the
    emitted `to_h` helper).
  The tail is mostly singletons; M3 is a long-tail milestone.

## Chosen item: a statically non-array RHS to a multiple assignment

Ruby's `a, b = 1` treats the value as `[1]`: the first target takes it, the rest
are nil. The Crystal emitter always writes a Crystal destructuring
(`a, b = 1_i64`), which indexes the scalar — the first program in the cluster.

## Attempts

1. **Broad fix** (scalar + literal-array underfill, plus refusals for splat and
   poly RHS). It fixed the target and made three BUILDFAILs honest refusals, but
   regressed **22 baselined PASSes** in a 40-program subset (the underfill path
   also fires on block-parameter destructuring, which the analyzer lowers to a
   MultiWriteNode: `|(lo, hi)|` emitted `lo = nil; hi = nil`). Reverted.
2. **Scalar path only.** A `TY_*` that is not an array, poly or unknown (Range
   included: no `to_ary`), all targets fresh locals → emit one assignment per
   target: the first takes the value, the rest `nil`. Manifest changed for
   exactly 3 programs.

## Result (scalar path only)

```
test_multi_write_scalar_rhs     BUILDFAIL -> PASS
test_hash_to_h_block_one_param  BUILDFAIL -> PASS   (bonus)
test_massign_underfill_nil      BUILDFAIL -> BUILDFAIL (other cause)
```

3-file subset: 2 PASS, 1 BUILDFAIL; no baselined PASS moved.

## Follow-up

The literal-array underfill (`a, b, c = [1, 2]`) and the poly RHS
(`a, b = <runtime array-or-scalar>`) need a runtime destructuring helper; the
underfill path must first distinguish a real masgn from a destructuring block
parameter (the analyzer's synthetic MultiWriteNode). The splat/post shapes are
still emitted through the general path and should be refused once that
distinction exists.
