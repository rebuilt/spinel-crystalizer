# A stored blockless `select` driven by `.with_index { }` (iteration 345)

## Finding

`test_stored_filter_enumerator_with_index` BUILDFAILs on
`undefined method 'with_index' for Hash(String, Int64)`: `e = h.select` stores
the materialized kept pairs (a Hash), and `e.with_index { |kv, i| … }` then has
no Crystal form (`cr_emit_with_index` handles a stored enumerator only when an
OFFSET argument is present).

## Experiment

Ruby's answer is not `each_with_index`'s: probed, `h.select.with_index { |kv, i|
i.odd? }` answers `{"b" => 2}` — a Hash of the pairs whose block answered
truthy — and `h.reject.with_index { |kv, i| i.zero? }` answers
`{"b" => 2, "c" => 3}`. So the shape is "a stored blockless select/reject,
filtered by the block", i.e. a second filter stage over the materialized pairs,
not a pairing iteration. Crystal's `Hash#each_with_index` answers the receiver,
so no one-call mapping exists; the lowering needs the enumerator's own stored
filter to be remembered (the `stored_filter` model), which is a rung.

## Result

No source change. Counts hold: PASS 1,243 expected, DIFF 66, BUILDFAIL 322,
REFUSED 6,306.
