# Multi-argument push/append onto a widening fresh literal (1 REFUSED→PASS)

Date: 2026-11-05 (iteration 709).

## Frontier item

STATE item (2): the multi-argument push arm. Iteration 703 landed the lift for a
ONE-argument push of a foreign element onto a fresh literal; multiple arguments
still took neither the lift nor the store path, so
`[ints.first, 2].push("y", "z")` stayed a refusal.

## Measured first, then narrowed

1. A lift for a FRESH builtin-call receiver (`"1 2".split << 3`,
   `[1,2].map{…}.push(:s)`) was implemented and measured: it is byte-identical on
   a probe but **corpus-neutral** except one still-BUILDFAIL program, and with
   the `append` route it exposed `test_push_onto_fresh_typed_array`
   (`String#bytes` returns `Array(UInt8)`, whose next push needs its own
   widening). Reverted — no gain.
2. The multi-argument literal lift is a gain: `cr_lit_push_needs_lift` now takes
   `(argv, argc)` and checks EVERY pushed argument against the literal's element
   types (a splat argument is skipped), and both the store-path condition and
   the lift emission drop their `argc == 1` gate. `append` (the Ruby alias) takes
   the same route only on this widening shape.

## Result

`test_array_push_lift_root` REFUSED→**PASS**, byte-identical to CRuby (it checks
the GC-rooted lift forms with 200 iterations of multi-argument pushes/appends,
including `[ints.first, 2].push("y", "z")` against `[1, 2, "x", "y", "z"]`).
Manifest delta: exactly ONE program (`NEW-EMIT`). Targeted 4-program run:
`array_push_lift_root` PASS, the other three hold their baseline status
(`array_local_append_prepend_widen` PASS, `array_push_multi_arg` PASS,
`array_push_lift_splat` REFUSED). No new DIFF, no exposure.

Gate: the full `crystal_agent_gate.sh` at `JOBS=12`.
