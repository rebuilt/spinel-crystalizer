# 2026-10-29 — `Enumerable#chunk` materialized with `.to_a` (+3 PASS), and the gap-store refusal

## `chunk`

Crystal has no `chunk` (its `chunk_while` is a different algorithm). Ruby's
`Enumerable#chunk { |x| key }` answers an Enumerator of `[key, members]` Arrays,
**omitting** elements whose block answer is nil; the corpus materializes it with
`.to_a`. The gated `sp_chunk` helper builds
`Array(Tuple(U, Array(T)))` — the runtime renders a Tuple like Ruby's Array, so
printing and `|key, members|` destructuring both agree — and implements the
nil-drop rule.

Only the `.to_a` shape is translated (a bare `chunk` is still an Enumerator and
keeps its refusal), and only for an Array receiver with no arguments.

Measured over all 17 corpus programs mentioning `.chunk`:

| old → new | programs |
|---|---|
| REFUSED → PASS | 3 (`test_array_slice_when_chunk`, `test_chunk_first_class`, `test_chunk_slice_float`) |
| anything → worse | 0 |

`test_chunk_family_size_nil` (Enumerator#size) and `test_unknown_typed_enum_value`
stay refused; `test_hash_chunk_pair_params` remains BUILDFAIL on its next gap.

## The gap-store refusal that `test_chunk_family_nil_elem` exposed

`chunk_family_nil_elem` starts `a = [1, 2]; a[3] = 5` and then reads `a` through
`slice_when`/`chunk` blocks. Ruby pads the hole with nil; the backend's
`cr_scan_gap_arrays` pre-pass widens the local to `Array(T?)` and emits
`sp_arr_gap_store` **only when every read tolerates nil** — here the block reads
do not, so the store was emitted raw and the program crashed with IndexError.

The index-write arm now refuses exactly that shape: a **scalar** array
(Int/Float/String element kind — object/container arrays have their own growing
store path) bound by a single literal-array write, stored at a positive literal
index past its length, when the pre-pass did not mark it nil-tolerant. The
first cut was too broad and refused two baselined-PASS programs
(`test_empty_array_index_store_object`, `test_int_array_array`, both object
arrays) — caught by running the 30 baselined-PASS programs with a literal index
store, then narrowed to the scalar kinds.

Effect beyond the crash: three BUILDFAILs become named refusals
(`test_str_inject_plus_nil`, `test_cmp_two_elem_reads`,
`test_array_delete_block_float_past_int`) and one DIFF does
(`test_int_elem_operand_order`) — the last one is honest per the contract but
leaves a stale inventory row for the next re-baseline.

Expected adopted-relative: **PASS 1,098**, DIFF 69, BUILDFAIL 348, REFUSED
6,422.
