# 2026-10-27 — one-sided Range queries

Item: `test_range_one_sided_queries` (BUILDFAIL, `undefined method '<=>' for
Nil` at `(..5).max`).

## Measurement (Ruby 4.0.6, the oracle)

```ruby
p (..5).max        # 5
p (..5).first      # RangeError
p (1..).last       # RangeError
p (1..).minmax     # RangeError
p (..5).to_a       # TypeError: can't iterate from NilClass
p (1..).count      # Infinity
p (..5).count      # Infinity
p (1..).size       # Infinity
```

Crystal's beginless range is `Range(Nil, Int64)`, so `max` compares `Nil`, and
a blockless `count` on an endless range would iterate forever.

## Change

`cr_one_sided_range` finds a literal one-sided Range through parentheses.
`cr_emit_call_special` then answers Ruby for the no-argument queries: `max` on
a beginless range is its end; `count` is `Float64::INFINITY`; `first`/`min` on
a beginless range and `last`/`max`/`minmax` on an endless one raise a
`RangeError` (a class emitted alongside when first used); `to_a` on a beginless
range raises Ruby's TypeError.

## Result

- `test_range_one_sided_queries`: BUILDFAIL → PASS.
- Manifest changed for exactly that one program. Gate green.
