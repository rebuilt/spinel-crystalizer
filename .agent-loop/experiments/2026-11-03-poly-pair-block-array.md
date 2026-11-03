# 2026-11-03 — a one-parameter pair block over a POLY receiver (latent divergence closed, no corpus move)

## Item

The measured residual of iteration 557: a ONE-parameter block over a Hash that
reaches the emitter through a POLY/UNKNOWN receiver kept the Crystal Tuple, so
Ruby's `[key, value]` Array rendering was wrong (`{"x", 1}` instead of
`["x", 1]`) whenever the receiver's static kind was not a hash.

## Measured first

Crystal resolves the block parameter per INSTANTIATION, so a run-time test is
enough:

```crystal
x.is_a?(Tuple) ? [x[0], x[1]] : x
```

Probed with a Tuple, an Array and an Int instantiation (and inside `map`): all
three compile and answer Ruby's shape; the impossible branch is pruned by
Crystal's `is_a?` narrowing.

## Landed

In `cr_emit_block`, the same pair-yielding method list as iteration 557, now for
a POLY/UNKNOWN receiver with ONE required parameter:

```crystal
h.map() do |__spp0|
  pair = __spp0.is_a?(Tuple) ? [__spp0[0], __spp0[1]] : __spp0
  …
```

A hash instantiation rebuilds the pair Array; an array element or a scalar is
Ruby's value unchanged.

## Measured

Manifest delta is 22 programs. All 22 were re-run through the corpus harness
against the adopted baseline: **ZERO transitions** (no PASS lost, no new DIFF, no
gain — the corpus programs that emit this shape were already answering Ruby's
value or were already non-PASS for other reasons). Probe (`def f(h) = h.map { |p|
p.inspect }` called with a Hash, an Int array and an array of pairs) is
byte-identical to CRuby. So this closes a latent divergence with no corpus move,
the same shape as iterations 513/522/527.
