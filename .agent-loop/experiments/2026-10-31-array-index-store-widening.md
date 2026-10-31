# Iteration 362: an index store widens a non-empty array literal (+1 BUILDFAIL→PASS)

## Hypothesis

Iteration 361 widened a non-empty array literal for `push`/`<<`/`unshift`/
`insert`/`concat`. The same disagreement exists for a single-index store:
`b = [0, 0]; b[1] = x` where `x` is an `Int64 | String` read is emitted
`b[1_i64] = x` on `Array(Int64)` and does not build. The pinned-carrier store
arm already exists (`sp_arr_idx_store(a, i, sp_box(v))`), so only the
declaration scan was missing.

## Experiments

1. Probe (`/tmp/exp/it3/p1.rb`): with the local already `Array(SpValue)`, a
   single-index store emits `sp_arr_idx_store(a, 0_i64, sp_box("x"))` and runs
   byte-identically to CRuby. So the store site is ready.
2. Adding `[]=` to `cr_literal_store_widens` widened six programs, and four of
   them became **REFUSED** ("an Array slice store on a widened Array(SpValue)
   receiver"). Those stores are `a[1..2] = [...]` (three-argument or Range
   index) shapes that the emitter deliberately refuses on a boxed receiver, so
   the scan must only count a single INTEGER index store:
   `argc == 2 && comp_ntype(argv[0]) == TY_INT`.
3. With that guard the delta drops to two programs. `test_array_index_gap`
   then failed at `sp_arr_gap_store(e, 5_i64, :z)`: the gap store's value was
   not boxed, and a boxed gap array needs the nil arm too. The gap arm now
   boxes the value (`cr_recv_pin_kind == 1`) and the widening branch spells the
   declaration `Array(SpValue | Nil)` when the local is in `gap_arrays`
   (`sp_arr_gap_store` pushes `nil` into the holes, which a plain
   `Array(SpValue)` rejects: `expected argument #1 to 'Array(SpValue)#<<' to be
   SpValue, not Nil`).

## Result

`test/array_index_gap.rb` now builds and its output is byte-identical to
CRuby (all seven lines, including the `[1, nil, nil, nil, nil, :z]` gap and
the negative index). Manifest delta is exactly two programs:
`test_array_index_gap` BUILDFAIL→**PASS** and `test_tuple_elem_local`, which
still BUILDFAILs on the next seam (`@v = two[0]` is emitted as
`Int64 | String` while the ivar slot is `String?` — the tuple literal-index
read typing, not the store). No regressions, no new DIFF.

Full gate: `JOBS=12 bash scripts/crystal_agent_gate.sh` → GATE: green.

## Conclusion

A single-index store of a foreign scalar element widens a homogeneous array
literal to the boxed carrier (with the nil arm when the array is a gap array).
Expected at HEAD: PASS 1,249, DIFF 66, BUILDFAIL 308, REFUSED 6,314.
