# The pop/shift `T?` rung, guarded (iteration 356)

## What changed from the reverted attempt

Iteration 354 applied the whole rung blanket-wise and regressed eight baselined
PASSes. Two guards make it safe:

1. **Empty-literal receivers keep the boxed helper.** `[].pop` has no element
   type to infer (`sp_arr_pop2([] of ?)`), which was one regression class; the
   arm now only takes `sp_arr_pop2`/`sp_arr_shift2` for a NON-EMPTY literal or a
   receiver whose mapped type is a concrete `Array(T)` without `SpValue`.
2. **The nilable registration is gated on the nil-use tally.** A first binding
   from `pop`/`shift` is registered in `nilable_locals` only when a later read
   is NOT nil-safe (`cr_all_reads_nil_safe`), so programs that merely print the
   value or ask `nil?` keep their plain binding.

Also: only `pop`/`shift` take the `2` helper (the arm covers min/max too), and
`cr_call_named` unwraps a parenthesized operand (`(r.shift)` is a
ParenthesesNode/StatementsNode), so `(r.shift) - (r.shift)` asserts both
operands.

## Result

Manifest delta is 25 programs (19 baselined PASS, 2 baselined DIFF, 4
BUILDFAIL). The targeted run over exactly those keeps all 19 PASSes and both
DIFFs and converts ONE BUILDFAIL: `test_call_arg_eval_order_scalar`
(`pop`/`shift` results used in a compound assignment). No regressions.
`test_bundle_classd_51` now gets past its pop/shift arithmetic and stops on the
parked boxed-dispatch gap (`poly().n()`).

Expected at HEAD: **PASS 1,244**, DIFF 66, BUILDFAIL 315, REFUSED 6,312.
