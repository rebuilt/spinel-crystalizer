# A splatted `dig` on a plain Hash receiver (5 PASS, 1 exposure)

Date: 2026-11-05 (iteration 724).

## Frontier item

The `SplatNode` sole-obstacle bucket. `test_dig_splat_receiver_order` showed
`hash_receiver.dig(*(print "K"; GC.start; [:key, 1]))` refused: the `dig` helper
arm only took Array/poly/unknown receivers, so a plain (non-boxed) HASH receiver
fell to Crystal's own `Hash#dig`, whose argument walker cannot take a spread.

## Implemented

The `dig` helper arm's receiver gate now also accepts a HASH receiver with a
splat argument when the hash is NOT the boxed carrier
(`cr_recv_pin_kind(recv) != 2`): `sp_dig_keys`/`sp_dig_step` already walk a Hash
by key (`x[k]?`), and the split of the fixed keys and the spread is the same as
for an Array. A boxed Hash keeps its own arm (which boxes its keys).

## Result

Five gains, byte-identical to CRuby:

* `test_array_dig_splat_trailing_keys` REFUSED→PASS,
* `test_dig_splat_receiver_order` REFUSED→PASS (the target),
* `test_dig_with_splat_keys` REFUSED→PASS,
* `test_hash_dig_into_array` BUILDFAIL→PASS.

Manifest delta 7 programs: the five gains plus one REFUSED→BUILDFAIL exposure
(`test_dig_recv_hold_rest`, whose next seam is a union receiver read) and
`test_range_poly_elem_ends` re-emitted without a status move. No PASS
regressions, no new DIFF.

Gate: the full `crystal_agent_gate.sh` at `JOBS=12`.
