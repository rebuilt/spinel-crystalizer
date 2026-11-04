# 2026-11-03 (4) — Float exponent padding: interpolation hook works, the broad hooks regress 19 programs (REVERTED)

## Item

The float-format family (`test_interp_single_buffer`, `test_float_to_s_fixed_1e15`):
Ruby's `Float#to_s` writes at least TWO exponent digits (`1.0e-05`) where Crystal
writes one (`1.0e-5`). The exponent-digit rule alone is exact (a one-digit
exponent is always padded by Ruby), so the padding was tried without touching the
fixed/scientific threshold.

## Measured

Three hooks were added with a gated `sp_flt_s(x : Float64) : String` that pads a
single-digit exponent:

1. interpolation of a Float expression (`"i=#{v}"`) — WORKS;
2. `p`/`puts`/`print`/`pp` with one statically-Float argument — works for the
   target;
3. an explicit `Float#to_s` (`puts v.to_s`) — needed because the test calls it.

With all three the target `test_interp_single_buffer` is byte-identical to CRuby,
but the corpus run over the 79 changed programs shows **19 regressions**, 18 of
them PASS→BUILDFAIL (e.g. `test_array_at_out_of_bounds` PASS→DIFF,
`test_array_gap_is_nil` PASS→BUILDFAIL, `test_range_one_sided_queries`
PASS→BUILDFAIL): the `to_s`/print hooks fire on receivers whose VALUE a helper
cannot stand in for (`to_s` answers a String where the site expects the Float, and
`p`/`puts` interact with the array/nil rendering arms).

Reverted. The rung needs the render-site decision to be a RENDER-ONLY fact (the
emitter knows a Float is only being turned into text), not a receiver-type fact —
i.e. the padding belongs in a `to_s(io)`-level shim for the emitted program, not
in call-site rewrites.
