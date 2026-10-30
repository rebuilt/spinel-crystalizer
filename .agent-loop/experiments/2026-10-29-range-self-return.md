# Self-returning iterators on a Range/Hash answer the receiver (iteration 269)

## Question

Two `window-semantics` DIFFs (`test_range_each_slice_returns_receiver`,
`test_range_each_slice_answers_receiver`) print the materialized member Array
where CRuby prints the Range: `(1..5).each_slice(2) { |s| s }` is `1..5`, the
emitted `(1..5).to_a.tap { ... }` answers `[1, 2, 3, 4, 5]`.

## Probe

The analyzer has two routes for a Range block iterator:

1. a synthesized `to_a` hop (marked `made_to_a = 1`) for the walks it rewrites;
2. a NATIVE call on the Range for the endless/endpoint-safe ones (each,
   each_slice, each_cons, ...).

`cr_emit_self_return_wrap` only claimed an Array/Hash receiver, so route 2
answered Crystal's nil and route 1 tapped the member Array. The probe also
showed the marker matters: a USER-written `(1..5).to_a.each_slice(2) { }` must
keep answering the Array, so the unwrap is gated on `made_to_a`.

## Fix

The self-return wrap now also claims a Range receiver (Crystal's Range answers
the same iterators), and for the synthesized `recv.to_a.<iter>` shape it taps
the INNER Range/Hash receiver instead of the materialized Array. The block is
still typed from the materialized array, whose window element shape is what the
container's iterator yields too.

## Measurement

Manifest delta is 8 programs. A targeted corpus run over exactly those reports:

- `test_range_each_slice_returns_receiver` DIFF→PASS
- `test_range_each_slice_answers_receiver` DIFF→PASS
- `test_hash_each_entry_literal` DIFF→PASS
- `test_range_step_block_value` REFUSED→PASS
- `test_range_each_fusion`, `test_range_each_no_block_param`,
  `test_string_upto_and_range` (baselined PASS) still PASS
- `test_enumerator_each_entry_receiver` still DIFF (its own Enumerator seam)

Expected at HEAD: **PASS 1,141**, DIFF 60, BUILDFAIL 313, REFUSED 6,423.
