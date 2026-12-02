# 2026-12-02 — the boxed answer of `min`/`max` and Ruby's sort comparator order

Iteration 8 of the 2026-12-02 run (phase n194). Item: close
`test_comparable_no_block_cmp`'s REFUSED→BUILDFAIL exposure from n193.

## The build error

    p(sp_arr_min(sp_nil_recv(bag, "min")).cents())
    Error: undefined method 'cents' for SpValue

`a.min`/`a.max` (blockless, no argument) on an ARRAY receiver is lowered by
`cr_emit_call_special` to `sp_arr_min`/`sp_arr_max`, whose generic overload
answers the element BOXED (`SpValue`, nil on empty). `cr_node_is_spvalue` did
not recognise that call, so the chained reader was emitted as a Crystal method
on the box.

Hypothesis: teach `cr_node_is_spvalue` that such a call answers the box, so the
boxed-dispatch seam (`sp_send_any`) fires. Measured: the emitted
`sp_send_any(sp_arr_min(...), "cents")` builds and agrees with CRuby, because
`sp_send_any`'s `SpObject` arm reaches the per-class `sp_box_send` table (which
already has a zero-argument `cents` arm).

## Two further seams the target exposed

1. **`minmax` map block.** `p bag.minmax.map(&:cents)` emitted
   `.minmax?.to_a.map { |__cr_elem| _spx = __cr_elem; _spx.cents }`; Crystal's
   `minmax?` is `T?`-typed, so the yielded element is `Money | Nil` while the
   analyzed block parameter is POLY. The read is now registered in
   `nilable_locals` (only for the `to_a` of a blockless `minmax` chain, via the
   new `cr_recv_minmax_array`), so a receiver use emits
   `sp_nil_recv(x, "cents")` — Ruby's `NoMethodError: undefined method 'cents'
   for nil` on the empty answer's nil elements, and the unboxed value
   otherwise. Probe: `p empty.minmax` still prints `[nil, nil]`.

2. **Sort comparator operand order.** After (1) the program built but five
   `comparison of X with Y failed` lines were reversed. Measured on both
   languages (`[1, 2].sort { |x, y| p [x, y]; x <=> y }`): CRuby compares
   `1 2`, Crystal compares `2 1`. For a total order the sign is the same, so
   `-sp_cmp_any(__spcy, __spcx)` sorts identically; for an incomparable pair it
   asks `sp_cmp_any` in Ruby's order, so the raised ArgumentError names Ruby's
   receiver. Applied to the one `sp_cmp_any` sort arm (the poly/mixed-array
   sort); the user-block `sp_sort_cmp` path is untouched.

## Oracle note

The committed `test/comparable_no_block_cmp.rb.expected` line 7 says
`comparison of Weight with String failed`; the installed CRuby 4.0.9 answers
`comparison of String with Weight failed` for that first 2-element sort. The
corpus compares against live CRuby, and the emitted program is byte-identical
to it; the `.expected` drift predates this rung (a qsort/libc order change) and
is not touched here.

## Measurement

Emission manifest delta is exactly 15 programs (11 baselined PASS, 3 REFUSED,
1 n193 BUILDFAIL). All 15 were rebuilt and re-run: **14 PASS / 1 BUILDFAIL**
(`test_const_alias_class_is_a`, the n193 class-alias exposure, unchanged
status), **0 PASS regressions and no new DIFF**. The target
`test_comparable_no_block_cmp` is REFUSED→BUILDFAIL→**PASS**, byte-identical to
live CRuby; `test_user_cmp_operand_union` (n193's refusals) also reads PASS.
Because every behavioural change requires an emission change, the manifest
delta is the complete affected set (it is a superset of the programs whose
`.cr` contains `sp_arr_min(`/`sp_arr_max(`).

Gate: `scripts/crystal_agent_gate.sh` green (agree=177 refuse=18 diverge=0;
inventory clean, 35 DIFF rows).

HEAD expects **PASS 2,473 / DIFF 35 / EXITDIFF 2 / BUILDFAIL 116 / REFUSED
6,533** (2,626 emitted); the claim line still points at run `20261202-110533`
until the driver's next run adopts n190–n194.
