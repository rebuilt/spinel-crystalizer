# `Hash#to_hash` is the receiver (+2 PASS)

Date: 2026-10-29 (iteration 252)
Frontier item: the `Hash#to_hash` gap, found at 251's tail (`test_hash_simple_returns`
became a BUILDFAIL on it) and confirmed by the refusal survey: nine programs
mention `.to_hash`, all REFUSED.

## Semantics (probed by the test itself)

`Hash#to_hash` answers the RECEIVER, not a copy: `h.to_hash.equal?(h)` is true and
a write through the answer is visible in `h`. Crystal has no `Hash#to_hash` at
all. The emitter already has the same identity rule for `Hash#to_h` (iteration
212); `to_hash` was simply missing.

## Implementation

An arm in the call emitter: `to_hash` with no arguments/blocks on a hash-typed
receiver (not a user method) emits the receiver. (`ENV#to_hash` — a copy — is not
a Hash receiver and is untouched.)

## Measurement

Manifest delta is two programs, both baselined REFUSED:

```
test_hash_to_hash_answers_receiver  REFUSED -> PASS
test_hash_simple_returns            REFUSED -> PASS   (also needed Hash#to_hash)
```

The end-to-end probe on `test_hash_to_hash_answers_receiver` is byte-identical to
CRuby (it checks `equal?` and a write through the answer). 0 PASS lost, no new
DIFF.

Expected at HEAD: **PASS 1,119**, DIFF 70, BUILDFAIL 323, REFUSED 6,425.
