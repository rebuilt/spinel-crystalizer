# The boxed-hash model's remaining seams (iteration 359)

Hand-patched `test_hash_new_block_container` (the program iteration 357 now
emits with a `Hash(SpValue, SpValue)` carrier) to measure what the next rung
needs, WITHOUT touching the runtime:

1. the compound assign `counts["x"] += 1` as
   `sp_hash_store_any(counts, sp_box("x"), sp_add_any(counts[sp_box("x")],
   sp_box(1)))` — measured working at the call site (iteration 358);
2. a `sp_hash_store_any(h : SpValue, k, v)` overload that unboxes the carrier
   (`raw.is_a?(Hash(SpValue, SpValue))`) for the NESTED store
   `nested["a"]["b"] = 1`;
3. the nested read `nested["a"]` must box its key too, and the value read back
   out (`sp_shovel_any(nested["a"], …)`) must reach the boxed ARRAY the default
   block stored — the patched program then fails on `<<` for NilClass, i.e. the
   boxed element's own method surface.

So the model needs three coordinated pieces (boxed key read, boxed-element
store, boxed element method surface), and the third is the parked
boxed-dispatch seam. Nothing here is a tail fix, and the store overload lives in
the UNCONDITIONAL runtime (`crystal_runtime.h`), so landing it re-emits all
1,625 programs and needs a full loop-owned run.

## Result

No source change. Counts hold: PASS 1,244 expected, DIFF 66, BUILDFAIL 313,
REFUSED 6,314. BLOCKERS' poly-hash entry now names these three pieces.
