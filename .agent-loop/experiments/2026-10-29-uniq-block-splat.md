# The `uniq` block row is shape-gapped (iteration 267)

## Question

`test_uniq_block_pair_splat` fails with "too many block parameters (given 2,
expected maximum 1)": `a.uniq { |x, y| x }` over an array of pairs, where Ruby
auto-splats each pair. `ty_block_yield` is the source of truth for the splat
desugar, and the `uniq`/`uniq!` array rows carried `IRF_GAP_FWD` (a documented
legacy gap: "ty_block_yield does not read the row"), so the emitter never saw a
1-value yield row.

Two other probes this iteration were measured and reverted:

- `s[i].ord` on a String index read: the `ord` arm only takes a definite String
  receiver, so `data[5].ord` (a NUL byte read) is refused. Extending the arm to a
  String index read emits correctly, but the two programs then stop on unrelated
  build errors (`data.length` on `String?`, and a top-level `@c` ivar), so it was
  REFUSED→BUILDFAIL with no PASS. Reverted.
- A `+"g"` (SpStr) global write pinned poly: the write fits, but the programs
  stop on the poly boundary (an `SpValue` argument to a `(SpStr | String)`
  parameter, and a yielded boxed block parameter missing the boxed shovel arm).

## Fix

Clear `IRF_GAP_FWD` from the two array rows (`uniq`, `uniq!`). `ty_block_yield`
now reports their single element yield, so `cr_emit_block` takes the auto-splat
row (`|__cr_elem| x, y = __cr_elem`) for a 2-parameter block. The flag also
gates the analyzer's boxed-element widening, so the shared analyzer was measured
too: `make test` is 8,240 pass / 0 fail.

## Measurement

Manifest delta is two programs: `test_uniq_block_pair_splat` BUILDFAIL→PASS and
`test_uniq_block` (a baselined PASS) that re-emits the same call with the splat
row and still PASSes. A targeted Crystal corpus run over exactly those two
reports both PASS.

Expected at HEAD: **PASS 1,136**, DIFF 64, BUILDFAIL 313, REFUSED 6,424.
