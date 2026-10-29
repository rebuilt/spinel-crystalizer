# `each_slice` short tail nil-fills its block parameters (DIFF→PASS)

Date: 2026-10-29 (iteration 256)
Frontier item: the next-smallest inventoried DIFF (`test_next_value_each_slice`
differed by one missing line).

## The divergence

`[1,2,3,4,5].each_slice(2).map { |a, b| a }` answers `[1, 3, 5]` in CRuby: the
last slice is `[5]`, so the block's `b` is nil (and unused). The emitter's splat
row wrote `a, b = __cr_elem`, and Crystal's `a, b = [5]` RAISES IndexError (it
indexes unchecked), so the program died after its first line.

## The fix, and the first cut that was too broad

Crystal has no nil-filling destructuring, so each parameter is taken with the
existing `sp_masgn_at(x, i)` (`x[i]?`) and asserted (`.not_nil!`) only where
`cr_target_all_nil_safe` says the body needs a non-nil value — the rule the
multiple-assignment arm already uses.

The first cut applied that to EVERY splat row and regressed four baselined
PASSes (`test_chunk_first_class`, `test_bundle_misc_c_23`, `test_issue_3225`,
`test_map_each_cons_typed`): those rows yield a Tuple, and `sp_masgn_at`'s tuple
overload answers a union of the tuple's element types, so the body's
`sum`/index calls stopped typechecking.

The variable-length row is `each_slice(n)` alone (its last slice may be short);
`each_cons(n)` always yields n, and the other rows yield fixed tuples. The
lowering is therefore restricted to the `each_slice` row — directly, or as the
bottom of a blockless window chain (`.each_slice(2).map { }` reaches the block
with `meth == "map"`, so a new `cr_window_chain_name` walks the receiver chain
to name the window).

## Measurement

Manifest delta is four programs: `test_next_value_each_slice` **DIFF → PASS**;
`test_each_row_boxed_params` changed emission but stays DIFF; the two baselined
PASSes that emit an each_slice splat (`test_each_slice_map`,
`test_each_slice_cons_to_a`) still PASS. 0 PASS lost.

Expected at HEAD: **PASS 1,121**, DIFF 68, BUILDFAIL 323, REFUSED 6,425. The
`test_next_value_each_slice` inventory row goes stale and must be removed at the
next adoption.
