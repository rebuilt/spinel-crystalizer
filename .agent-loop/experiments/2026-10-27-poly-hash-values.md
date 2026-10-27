# 2026-10-27 — pinned-hash block yield: +1 PASS, −2 PASS

- Driver iterations 2–4; the turn was interrupted by three consecutive provider
  blocks ("Provider blocked the response"), so the change was left uncommitted.
- Corpus keys: `test_hash_one_class_values` (BUILDFAIL → PASS with the change),
  `test_hash_each_key_value` (PASS → DIFF), `test_poly_poly_hash_each_value`
  (PASS → DIFF). Net −1 PASS, reverted.

## What the change did

Three parts, saved in `2026-10-27-poly-hash-values.patch`:

1. `spvalue_locals`: a local whose write emits a boxed value although the
   analyzer typed it as a user class is unboxed on read (`sp_unbox_as`).
2. A `values`/`keys` **call** over a pinned hash counts as a pinned receiver,
   so `hash.values.map { |v| ... }` enters the poly-block path.
3. A pinned hash uses the hash yield rows (`TY_POLY_POLY_HASH`) instead of
   `TY_POLY_ARRAY`.

## Result

- Part 3 is what fixes `test_hash_one_class_values`: the block binding becomes
  `it = sp_unbox_as(__cr_elem, Item)`, so `it.describe` type-checks.
- Part 3 also makes `each_key`/`each_value` on a `Hash(SpValue, SpValue)` keep
  the value boxed: the block calls `sp_send("to_s")` on `SpBox(Array(Int64))`,
  and `sp_box_send` raises `undefined method 'to_s' for ...`. That is the two
  PASS → DIFF regressions.
- Parts 1 and 2 alone are neutral on the five-program subset: no transition,
  no gain. The +1 depends on part 3.

## Next attempt

Apply the hash yield row only when the hash's **value type is a concrete
class** (the one-class case), keeping `TY_POLY_ARRAY` for a poly-poly hash.
Check the receiver's value type rather than the pin kind alone. If the emitter
cannot see it, the alternative is a `sp_box_send` `to_s`/`inspect` fallback in
`crystal_runtime.h`; that is a runtime change, so every emitted `.cr` hash moves
and the delta corpus degenerates to a full run (correctly).

## Provider note

All three turns ended with `Provider blocked the response` on
`opencode-go/deepseek-v4.1-flash`; `LOOP_FAIL_LIMIT=3` stopped the driver
(exit 5). Retry with the same model once, or override:
`LOOP_MODEL=opencode-go/kimi-k3.1-pro#high`.
