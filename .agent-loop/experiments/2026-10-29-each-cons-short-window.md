# `each_cons` with a short window nil-fills its block parameters (iteration 268)

## Question

`test_each_row_boxed_params` (a `window-semantics` DIFF) runs
`c.each_cons(n) { |q, qr| p [q, qr] }` with n a parameter equal to 1. Ruby
yields a one-element window and auto-splats it, nil-filling `qr`; the emitter's
plain destructure `q, qr = __cr_elem` raised IndexError. Iteration 256 had
restricted the nil-safe `sp_masgn_at` row to `each_slice`, because applying it to
every splat row regressed four baselined PASSes whose element is a Tuple (the
helper's `[i]?` answers a union of the tuple's element types).

## Probe

```sh
bin/spinel --target crystal test/each_row_boxed_params.rb -S
#   c.each_cons(n) do |__cr_elem3|
#   q__bp67, qr__bp67 = __cr_elem3      # IndexError: n == 1, two params
```

The each_cons element is always a window ARRAY, never a Tuple, so `sp_masgn_at`'s
`[i]?` keeps the element type (unlike the Tuple rows that regressed at 256).

## Fix

The splat row now takes the nil-safe form for `each_cons` on an array/Range/
pinned-array receiver when the window size is not a literal at least as large as
the block's arity (a value `n`, or a literal below it). A literal `n >= pn`
keeps the plain destructure and its non-nil types.

## Measurement

Manifest delta is four programs: `test_each_row_boxed_params` DIFF→PASS plus the
three baselined PASSes that also emit an each_cons splat
(`test_each_cons_block_destructure`, `test_enum_window_of_window`,
`test_range_each_slice_cons`). A targeted corpus run over exactly those four
reports all PASS.

Expected at HEAD: **PASS 1,137**, DIFF 63, BUILDFAIL 313, REFUSED 6,424.
