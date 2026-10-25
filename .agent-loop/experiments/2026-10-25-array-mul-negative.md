# 2026-10-25 — `Array#*` with a literal negative count

- Date: 2026-10-25 (iteration 12)
- Corpus key / file: `test_array_mul_negative_raises` (DIFF, fixable)
- Hypothesis: Ruby evaluates `[...] * -n` and raises
  `ArgumentError("negative argument")`; Crystal raises the same class with the
  text `"Negative array size: -3"`. The test rescues and prints `e.message`,
  so the text is the whole divergence.
- Cheapest discriminating test: emit/build/diff the target; then measure the
  manifest blast radius.

## Options considered

1. **Runtime helper** `sp_ary_mul(a, n)` for every `Array * Int` call. Correct
   for dynamic negative counts too, but changes every array-repetition emission
   in the corpus (manifest churn on many programs) and needs the array element
   type threaded through.
2. **Constant fold** the guaranteed raise when the receiver is an all-literal
   array and the count is a negative integer literal. Exact: the only work Ruby
   does before raising is constructing a side-effect-free array literal. A
   non-literal receiver (`make * -3`) keeps the native call, because evaluating
   the receiver is observable.

## Change

In `cr_emit_binop_call`, `*` with an `NK_ArrayNode` receiver whose elements are
all scalar literals (`cr_node_is_literal`: Integer/Float/String/Symbol/true/
false/nil) and a negative `NK_IntegerNode` count emits
`raise ArgumentError.new("negative argument")`.

```
w = ["a"] * 0_i64
p(w)
begin
  raise ArgumentError.new("negative argument")
rescue e : ArgumentError
  puts("AE2: #{e.message()}")
end
```

## Result

- Target: DIFF → **PASS** (`[]` / `AE2: negative argument`).
- Emission manifest changed for **exactly one** program — the target — so no
  other program can move.
- 2-file subset (`array_mul_negative_raises`, `string_multiply_overflow`):
  1 PASS, 1 DIFF (the latter remains environmental oracle drift).

## Conclusion: keep

A one-arm fold with an exactly-one-program blast radius. The dynamic-negative
shape (`a * n` with a negative runtime `n`) still carries Crystal's message;
that needs the operator-wide helper and is left as documented follow-up.

## Follow-up

The sibling row `test_array_negative_index_too_small` needs Ruby's
`"index -999 too small for array; minimum: -3"` text, which is a store-path
helper (the index and the array length are both needed at raise time).
