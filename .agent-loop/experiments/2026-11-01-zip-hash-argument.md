# `Array#zip` with a Hash argument

Date: 2026-11-01 (iteration 450). Frontier: the fixable DIFF row
`test_array_zip_empty_hash_arg`.

## Question

Ruby enumerates a Hash as its `[key, value]` pairs, so

```ruby
p [1, 2].zip({})          # [[1, nil], [2, nil]]
p [1, "a"].zip({}, {b: 2}) # [[1, nil, [:b, 2]], ["a", nil, nil]]
```

The emitted program produced no stdout at all; the binary died on
`[1, 2].zip(Hash(SpValue, SpValue).new)` with
`Unhandled exception: Index out of bounds (IndexError)` inside Crystal's own
`zip`.

## Measurement

- The argument was emitted raw (`Hash(SpValue, SpValue).new`, `{ :b => 2_i64 }`)
  and Crystal's `zip` reads its argument positionally, which a Hash cannot do.
- A Hash argument is also SHORTER than the receiver in the general case, and
  Crystal's `zip` raises on a short argument while `zip?` pads with nil — which
  is exactly Ruby's answer.
- A one-file Crystal probe confirmed the spellings:

  ```crystal
  p [1_i64, 2_i64].zip?(h.to_a.map { |kv| [kv[0], kv[1]] })   # {1, [:b, 2]}, {2, nil}
  ```

  (Crystal renders the pair as a Tuple; the `zip` arm already appends
  `.map(&.to_a)` for Ruby's Array shape.)
- Three shapes had to be covered, all measured through the test:
  - the plain argument and a parenthesized one (`zip(({}))` — the hash test has
    to peek through `ParenthesesNode`),
  - a POLY receiver: `[[1], [2]].map { |a| a.zip({}) }` types the block
    parameter `poly` even though the element is an Array, so the array test
    alone skipped the arm,
  - the BLOCK form (`[1, 2].zip({}) { |x| p x }`), which had its own all-Arrays
    guard.

## Implementation

In both `zip` arms a Hash argument is materialized as its Ruby pairs

```crystal
(<arg>).to_a.map { |kv| [kv[0], kv[1]] }
```

and forces the padding form (`zip?`, or `sp_zip_pad` in the block arm). The
hash detection peeks through parentheses; the non-block arm also accepts a
POLY/object-array receiver when a hash argument is present.

## Result

Manifest delta is exactly 1 program. A targeted run of it gives
`test_array_zip_empty_hash_arg` DIFF→**PASS**, byte-identical to CRuby on all
nine lines (including the block form's two yields and the nested `map`).
Gate green (inventory unchanged -- the row stays until the next full run --
ledger agree=107 refuse=19 diverge=2).

Expected at HEAD: **PASS 1,392**, DIFF **98** (8 fixable), BUILDFAIL 320,
REFUSED 7,347. Next item: the remaining 8 fixable DIFF rows
(`test_route_bang_to_s_arg`, `test_optional_format_operand_hold`,
`test_primitive_eq_user_class`, `test_static_class_test_on_array_class_eqq`, ...).

Note for the next iteration: `test_primitive_eq_user_class` differs on
`5 == Wrapper.new(5)` only. CRuby's `Integer#==` DELEGATES to the other
operand's `==` for a non-Numeric, so the faithful spelling swaps the operands;
the blocker is that a class whose emitted `==` parameter is annotated (Box's is
`(String | SpStr)?`) would then reject the numeric argument, so the swap needs a
guard on the callee's parameter spelling.
