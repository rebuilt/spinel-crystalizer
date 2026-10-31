# `Hash.new { |h, k| }` spells the boxed carrier when the hash is poly (iteration 357)

## Finding

Crystal cannot infer `K`/`V` from a block-only `Hash.new` ("can't infer the type
parameter K"), so the three programs in that cluster BUILDFAILed. The analyzer
type of such a hash is `TY_SYM_POLY_HASH`/`TY_STR_POLY_HASH`, which
`cr_map_type` declines — and the boxed spelling `Hash(SpValue, SpValue)` broke
every READ in the earlier probe (`words["a"]` needs `words[sp_box("a")]`).

## Change

The read side already boxes the key when the receiver is a PINNED poly hash
(`cr_recv_pin_kind == 2`); what was missing is that the local bound to
`Hash.new { |h, k| }` was never pinned. `cr_empty_literal_kind` now answers 2 for
a block-only `Hash.new` whose analyzer type is poly, so the local-write arm
registers the pin, and the `Hash.new` arm spells `Hash(SpValue, SpValue).new`
for it (a concrete hash keeps its own type).

## Result

Manifest delta is 3 programs: `test_hash_new_block_container` and
`test_hash_new_block_key_type` BUILDFAIL→**REFUSED** (their next unsupported
construct is named: "an index compound assignment whose receiver or index shape
is outside the concrete single-index form" — `counts["x"] += 1` on a boxed
hash), one unchanged BUILDFAIL. No PASS, no regression, no new DIFF. This is the
M3 contract's BUILDFAIL→named-refusal conversion and the first half of the
boxed-hash model. Expected at HEAD: **PASS 1,244**, DIFF 66, BUILDFAIL 313,
REFUSED 6,314.
