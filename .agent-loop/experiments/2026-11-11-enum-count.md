# `count` on a blockless pair Enumerator

Iteration 920, 2026-11-11. Item: `test/gc_ivar_set_receiver_root`
(BUILDFAIL, named by iteration 919), whose emitted program stopped on

```
undefined method 'count' for Enumerator(Array(Array(Int64) | Int64))
```

## Hypothesis

The analyzer desugars `x.each_with_index.count { |a, j| ... }` into a
`__enum_count__0` call that carries the RECEIVER as argument 0 (the same
shape iterations 611–612 measured for `map`/`each_with_index`). The
emitter's `cr_enum_passthrough` rewrites that to `recv.count { }` on the
runtime `Enumerator` wrapper, which defines only
`to_a/size/next/peek/rewind/first/take/each/map/select/reject`. Crystal's
`Iterator` has no `count` either. Ruby's `Enumerable#count` is:
no argument → the size, an argument → the number of equal elements, a
block → the number of truthy answers.

The second half is the block ARITY: the runtime wrapper stores Ruby's
`[element, index]` pair as an Array, and Crystal refuses a 2-parameter
block over an Array element ("too many block parameters"), while a
Tuple element auto-splats. So the block needs the same destructure the
`each_slice`/`each_cons` window rows use.

## Probes (`/tmp/exp/count_enum`)

- `crystal run` of a class `Enumerator(T)` reopen with
  `count(x)`, `count(&block : T ->)` and an emitted
  `do |__cr_elem| a, j = __cr_elem` destructure: answers 3/1/2/1 for the
  expected shapes, and `arr.count { |a, b| }` on an Array of 2-element
  Arrays fails to compile ("too many block parameters") while
  `a, b = [1, 2]` destructures fine.
- Debug print of `comp_ntype(receiver)` in `cr_emit_block`: 48 =
  `TY_ENUMERATOR`; the call itself reaches the emitter as
  `__enum_count__0` with `recv < 0`, so a flag keyed on the plain name
  `count` in `cr_emit_call`/`cr_emit_call_special` never fires.

## Change

- `uses_enum_count` (new gated prelude block): reopens
  `class Enumerator(T)` with `count(x)` and `count(&block : T ->)`.
- the `__enum_*` passthrough arm sets the flag when the translated name is
  `count` and argument 0 is `TY_ENUMERATOR`; the blockless one-argument
  form (the desugared receiver) emits `.size`, Ruby's no-argument count.
- `cr_emit_block`'s auto-splat row gains `count` on a `TY_ENUMERATOR`
  receiver, so a 2+ parameter block binds `__cr_elem` and destructures the
  pair Array (the window-row spelling).

## Result

Manifest delta is exactly `test_gc_ivar_set_receiver_root`, which goes
BUILDFAIL→PASS byte-identically to CRuby. A targeted run of the 40
`each_with_index` programs and the 30 `.count` programs shows no
PASS→anything transition. Gate green.
