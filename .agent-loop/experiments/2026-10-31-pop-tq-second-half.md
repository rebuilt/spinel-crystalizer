# The `T?` pop/shift rung, both halves: 8 PASS regressions (iteration 354)

## What was built

All five pieces of the plan from iteration 353:

1. a conditional `sp_arr_pop2`/`sp_arr_shift2` (`T?`) for a CONCRETE typed array;
2. `pop`/`shift` added to `cr_value_maybe_nil`'s name list;
3. the nilable registration added to the DECLARATION wedge (not only the rebind
   path);
4. `cr_emit_operand_nn` in the compound-assign arm (so `sum += item` asserts);
5. `cr_value_maybe_nil` asserted in `cr_emit_operand_nn` (so `sum += items.pop`
   asserts too).

With all five, `test_bundle_classd_51` gets past its pop/shift arithmetic
(`sum += item.not_nil!`, `sum += sp_arr_pop2(items2).not_nil!`) and stops on its
next gap — a call on a boxed `SpValue` (`poly().n()`), the parked boxed-dispatch
seam.

## Measurement

Manifest delta is 38 programs. The targeted run over exactly those:
**1 BUILDFAIL→PASS** (`test_call_arg_eval_order_scalar`) and **8 baselined
PASS→BUILDFAIL** (`test_empty_array_pop_shift_minmax_nil`,
`test_empty_int_array_min_max`, `test_endless_method`,
`test_int_array_rotate_window`, `test_int_int_hash_keys_values`,
`test_paren_operand_rooted_beside_alloc`, `test_str_array_min_max`,
`test_typed_array_empty_returns_nil`). A net regression, so the whole change is
reverted.

The regressions are the nilability widening itself: making `pop`/`shift` results
nilable (and asserting them in compound assignments) changes the emitted type of
locals those programs keep using non-nil, and the `T?` helper re-types arrays
whose element kind the programs rely on.

## Result

No source change. Counts hold: PASS 1,243 expected, DIFF 66, BUILDFAIL 316,
REFUSED 6,312. The rung needs a per-program nil-use decision (which reads are
nil-tolerant) rather than the blanket widening measured here.
