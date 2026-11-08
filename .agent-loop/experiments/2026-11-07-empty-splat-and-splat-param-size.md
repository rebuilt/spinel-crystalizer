# Empty array-literal splats drop, and a splat block parameter's size uses the union dispatch (1 BUILDFAIL->PASS)

`test_array_literal_minmax_splat` combines two seams.

## Seam A: `*[]`

`[7, *[]].max` / `[*[], *[]].max`: the emitter spelled the empty poly literal
as `sp_splat_list(Array(SpValue).new)`, which unions `SpValue` into the
literal's element type; `sp_arr_max`'s `a.max` then cannot compare. Probed by
hand: dropping the splat (`[7_i64]`) and replacing the all-dropped literal with
`Array(SpValue).new` builds and answers exactly CRuby (nil for the empty max).

Fix: the array-literal emitter skips a splat whose expression is a statically
EMPTY ArrayNode; when every element is such a splat it emits
`Array(SpValue).new`.

## Seam B: `bytes.length` in a pair block

`tracks.values.map { |bytes, _| bytes.length }`: the analyzer's auto-splat
destructure binds `bytes` to the yielded Array's element union
(`Int64 | String`), so Crystal's `.length` has no single arm. Ruby's answers are
the union dispatch's: String length, Integer#size = 8 (and `length` raises).
Hand-probed that routing the read through `sp_len_any` answers CRuby for both
kinds.

Fix: the splat destructure registers each parameter name in a new
`g->splat_params` name set, and the `size`/`length` union arm now covers
`cr_local_is_splat_param` (it already excludes a user method of the name).

## Measurement

Manifest delta is exactly two programs, both run through the corpus harness:
`test_array_literal_minmax_splat` BUILDFAIL->**PASS**, and the iteration-800
gain `test_sort_by_with_index_offset` re-emits (its key block's size read now
takes the same dispatch) and stays PASS. No PASS regressions, no new DIFF.
`bash scripts/crystal_agent_gate.sh`: green (inventory 32 rows; ledger
agree=108 refuse=19 diverge=2).

## Conclusion

One BUILDFAIL->PASS. HEAD: PASS **1,719** / DIFF 32 / BUILDFAIL **212** /
REFUSED 7,194.
