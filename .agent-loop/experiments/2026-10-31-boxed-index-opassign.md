# A boxed-hash index compound assignment (iteration 358)

## Hypothesis

`counts["x"] += 1` on a `Hash(SpValue, SpValue)` (the carrier iteration 357 now
emits for a block-only `Hash.new`) is refused as "an index compound assignment
whose receiver or index shape is outside the concrete single-index form". The
boxed read/store pair is expressible:

```crystal
sp_hash_store_any(counts, sp_box("x"), sp_add_any(counts[sp_box("x")], sp_box(1)))
```

(the key must be a literal because it is emitted twice; the read runs the
default block on a miss exactly as Ruby's `h[k]` does).

## Measurement

The arm emits that form correctly (`sp_hash_store_any(counts, sp_box("x"),
sp_add_any(counts[sp_box("x")], sp_box(1_i64)))`), but the program still does
not build: the NEXT line, `nested["a"]["b"] = 1`, reaches the prelude's generic
store helper with a String index —
`when Array then a[i] = v` — "expected argument #1 to 'Array(SpValue)#[]=' to be
Int or Range, not String". That is the nested boxed-element store, a separate
seam of the boxed-hash model.

No program gains a PASS from the compound-assign form alone, so it is reverted
and belongs with the nested boxed-element store.

## Result

No source change. Counts hold: PASS 1,244 expected, DIFF 66, BUILDFAIL 313,
REFUSED 6,314.
