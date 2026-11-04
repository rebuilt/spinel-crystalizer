# 2026-11-03 (3) — auto-splat nil-fill: blanket nilable params measured and REVERTED (no source change)

## Item

`test_block_autosplat`'s `triple([["p", 1]])`: a THREE-parameter block over
2-element array elements. Ruby binds `c = nil`; the emitter's `splat` path keeps
the plain Crystal destructure (`a, b, c = __cr_elem`), which RAISES IndexError.

## Experiment

The `splat` path already knows the shape (one yielded element, several parameters)
and the `each_slice` row already takes `sp_masgn_at`'s `[i]?` form. Two variants
were measured:

1. **`slice_row = splat`** (every splat row uses `sp_masgn_at`, assertions kept):
   `test_block_autosplat` BUILDS but a `.not_nil!` fires where Ruby nil-fills —
   `cr_target_all_nil_safe` answers "unsafe" for `out << [a, b, c]` (an
   array-literal element use).
2. **`slice_row = splat` + no assertion** (`safe = 1` for splat rows): the target
   is byte-identical to CRuby, but the corpus run over the 38 changed programs
   shows **22 PASS→BUILDFAIL regressions** — every window row
   (`each_slice`/`each_cons` chains) needs its parameters CONCRETE, and making
   them nilable breaks their bodies.

Reverted. The rung needs `cr_target_all_nil_safe` to accept the array-literal /
`sp_box([...])` element use (so `sp_masgn_at` can keep its assertion for window
rows while the pair rows go nilable), which is a change to the shared nil-use
analysis, not a one-line gate.

No source change; tree at HEAD, gate green, counts unchanged
(**PASS 1,500 / DIFF 70 / BUILDFAIL 311 / REFUSED 7,276**).
