# `Hash#update` with a block as `merge!` (implemented, measured, REVERTED)

Date: 2026-11-05 (iteration 689) — no source change.

## Implemented

Ruby's `Hash#update` IS `merge!` — with or without a conflict block, whose
callback is `|key, old, new|` in both languages (probed: Crystal's
`merge!(other) { |k, o, n| }` answers the same values). Crystal's own `update`
yields only the old value, so the BLOCK form of `update` on a Hash receiver was
translated to `merge!` in `cr_translate_name`.

Probe: `g = {a: 1}; g.update({a: 5}) { |k, o, n| o - n }` → `{a: -4}`, exactly
CRuby.

## Measured

Manifest delta 3 programs; all emitted and run:

```
test_hash_block_valued_next:        REFUSED -> BUILDFAIL
test_hash_merge_block_rooted_stress: REFUSED -> BUILDFAIL
(third program: changed text, status unchanged)
```

**Zero gains**: `test_hash_block_valued_next` (iteration 687's exposure, the
target) then fails at `argument #2 of yield expected to be SpValue, not
(Int64 | SpValue)` — the boxed merge-block value model — and the second program
exposes a new seam of its own. Three downgrades, no PASS ⇒ reverted; the tree is
at HEAD.

## Conclusion

The `update`-block translation itself is exact, but the corpus's `update`
programs are all boxed/union merge blocks, so it cannot land before the
value-model rung. Recorded for that rung.

## State

Tree at HEAD (`b2dc4d37c`), gate green (manifest PASS, inventory PASS at 32
rows). Counts unchanged: **PASS 1,591 / DIFF 32 / BUILDFAIL 273 / REFUSED 7,261**.
