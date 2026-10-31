# Four tail singletons examined; all sit on parked rungs (iteration 348)

Each of the remaining singleton BUILDFAILs was opened and traced; none is a
self-contained emitter bug.

1. **`box[0].sum` — `undefined method 'sum' for Int64 (Array(Float64) | Int64)`**
   (`test_boxed_float_array_empty_sum`). The receiver is a UNION because the
   literal holds an array and an integer; Ruby dispatches on the run-time class
   (Array → Enumerable#sum, Integer → NoMethodError). That is the parked
   "union method-name split" rung.

2. **`v.to_i` — `undefined method 'to_i' for Nil (Int64 | Nil)`**
   (`test_block_next_value_join`). `v = yield(e)` inside a block whose result
   may be nil; Ruby answers 0 for `nil.to_i`. The emitter does not know the
   yield's nilability (it is Crystal's own inference), so the assert/`|| 0`
   cannot be placed without the nil-flow-through-yield model.

3. **`key.hash.to_u32!` inside Crystal's own `Hash#hash`**
   (`test_hash_reader_as_key`). A user `def hash` returns `Int64 | Nil`; Crystal's
   hash computation requires a non-nil UInt32. Ruby's contract (an Integer from
   `hash`) is not enforced by the emitter, and the fix is a nilable-return rule
   for user `hash` methods — part of the nil-flow rung.

4. **`undefined method 'values_at' for S`** (`test_struct_values_at_float_offset`).
   The Struct arm covers the zero-argument and Symbol/String forms; Float
   offsets, Ranges and the exact `IndexError: index N outside of array bounds:
   -3...3` text are a rung of their own.

## Result

No source change. Counts hold: PASS 1,243 expected, DIFF 66, BUILDFAIL 316,
REFUSED 6,312.
