# Two measured dead ends around poly/union receivers

Iteration 633 (2026-11-04). No source change: both candidate rungs were built,
measured, and reverted.

## A. min/max on a boxed array (`test_array_literal_minmax_splat`)

Crystal's `Array#max` on a union element type (`Int64 | SpValue`) calls the
union's `<=>`, which no member defines, so the emitted `sp_arr_max([7, *xs])`
does not build. Folding through `sp_cmp_any` (a gated
`sp_arr_max_cmp`/`sp_arr_min_cmp`) fixed that error and the program then failed
at the NEXT seam: `tracks.values.map { |bytes, _| bytes.length }` binds `bytes`
to the union element of the pair (`String | Int64`) and `bytes.length` is
emitted raw. A fix needs a block-parameter union pin (or typed pairs), not the
min/max fold. The fold alone moved 5 programs with no status gain, so it was
reverted.

## B. a boxed array element read (`test_hash_one_class_values_bounds`)

`@h.values()[0].n` emitted `.n` raw on the SpValue element. Teaching
`cr_node_is_spvalue` that an index read of a `TY_POLY_ARRAY`/pinned carrier is
an SpValue fixed that call, and the program then failed on
`sp_hash_fetch(h, "x").n` — a *helper-returned* SpValue, which the same
predicate cannot see (it would need a list of every boxed-read helper). The
broad attempt changed 46 programs (25 PASS, 19 BUILDFAIL, one REFUSED now
emitting) with no PASS gain, so it was reverted.

## Conclusion

The durable fix for both is the boxed-container model (one emitted spelling per
widened container plus a typed element surface), which the STATE queue already
carries as a later rung. This turn records the measurements and leaves the tree
at HEAD.
