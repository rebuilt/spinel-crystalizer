# The `sort_by.with_index` pair is a Tuple; blockless `sort_by` is an Enumerator

(iteration 800, 2026-11-06)

## Item

`test_sort_by_with_index_offset` (`undefined method '-' for String
(Int32 | String)`) — the longest-standing positional-pair rung.

## Measurement

The analyzer's `sort_by.with_index` desugar builds 2-element pair Arrays
`<__wi_v_TAG>, (__wi_i_TAG + k)`; the key block then destructures the pair
(`s, i = __cr_elem`) and an Array's element union types BOTH params, so `-i`
had `Int32 | String`. A Crystal TUPLE destructures positionally (verified:
`a, b = {1, "a"}` types each position) and `pair[0_i64]` still reads (verified).
A second seam: blockless `sort_by` emitted Crystal's `sort_by` (which needs a
block); CRuby answers an Enumerator over the receiver's elements in their
ORIGINAL order (probed: `[3,1,2].sort_by.each` yields 3,1,2), which the runtime
`Enumerator` shim wraps.

## Change

- The array-literal emission recognises exactly the desugar pair shape
  (`cr_wi_pair_shape`: first element a `__wi_v_` local read, second a
  `__wi_i_` local plus an Integer) and emits a Crystal Tuple.
- A blockless `sort_by` on an array/range-free receiver emits
  `Enumerator.new(<recv>)`, Ruby's original-order Enumerator.

## Result

Manifest delta exactly ONE program: `test_sort_by_with_index_offset`
BUILDFAIL->**PASS**, byte-identical to CRuby (all five chain outputs and the
two `Enumerator` class checks). No PASS regression, no new DIFF. Gate green
(`JOBS=12`; manifest PASS, inventory PASS at 32 rows, ledger agree=108
refuse=19 diverge=2). Counts at HEAD expected: **PASS 1,710 / DIFF 32 /
EXITDIFF 2 / BUILDFAIL 218 / REFUSED 7,197**.
