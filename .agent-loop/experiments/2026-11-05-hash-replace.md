# `Hash#replace` with matching K/V goes through a helper (2 REFUSED→PASS, 1 exposure)

Date: 2026-11-05 (iteration 687)
Item: the survey's per-name refusal `replace` (10 programs whose first obstacle is
`Crystal's Hash has no replace`).

## Measurement

Ruby's `Hash#replace(other)` swaps the receiver's CONTENTS in place and answers
the receiver; Crystal's Hash has no such method. A helper over one K/V pair

```crystal
def sp_hash_replace(h : Hash(K, V), other : Hash(K, V)) : Hash(K, V) forall K, V
  h.clear
  other.each { |k, v| h[k] = v }
  h
end
```

is exact — the receiver is cleared and refilled, so its identity and every alias
stay valid, and the answer is the receiver as in CRuby.

## Change

* `cr_missing_method`: the Hash `replace` refusal now stands only when the call
  does not have exactly one argument whose analyzer type is the RECEIVER's (a
  mismatched K/V would not compile through the helper).
* `cr_emit_call_special`: a matching `replace` routes through the gated
  `sp_hash_replace`.

Probe: `h = {a: 1}; r = h.replace({b: 2, c: 3}); p h, r.equal?(h)` emits and
prints `{b: 2, c: 3}` / `true`, exactly CRuby.

## Validation

* Manifest delta 3 programs, all emitted and run:
  `test_hash_replace_variants` and `test_hash_transform_keys_bang`
  **REFUSED→PASS**, plus one recorded REFUSED→BUILDFAIL exposure
  (`test_hash_block_valued_next`, which the same shape unblocks and which then
  fails at its next seam). **0 PASS regressions.**
* Gate green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2 — the first run
  reported the documented difference-test flake and passed on the re-run with
  `--jobs 12`).

Counts at HEAD: **PASS 1,591 expected / DIFF 32 / EXITDIFF 2 / BUILDFAIL 273
expected / REFUSED 7,261**.
