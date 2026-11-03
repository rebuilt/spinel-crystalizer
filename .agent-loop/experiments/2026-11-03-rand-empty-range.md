# 2026-11-03 — `rand` over an empty integer range answers nil (1 DIFF→PASS)

## Item

`test_issue_3221` lost its last two lines:

```ruby
b = (5..2)        # empty range
p rand(b)         # CRuby nil
```

Crystal raises `ArgumentError("Invalid range for rand: 5..2")`.

## Measured first (CRuby)

```
rand(5..2)   -> nil     rand(5...5) -> nil
rand(5..5)   -> 5       rand(5...6) -> 5
rand(-3..-1) -> -2
```

Crystal agrees on every non-empty shape; only the EMPTY integer range differs
(it raises).

## Landed

In the `rand` arm, when the argument is a Range LITERAL — directly or through a
local whose only write is one (`cr_local_single_write_value`) — with integer
endpoints, and the range is empty (`begin > end`, or `begin >= end` for an
exclusive range), the call folds to `nil`. A literal range (or a read of a
single-write local) has no side effect to skip, so the fold is exact.

## Measured

Manifest delta is exactly ONE program. Through the corpus harness
`test_issue_3221` goes **DIFF→PASS** (byte-identical to CRuby), and two
co-checked programs keep their PASSes.

## Also re-checked this turn

The iteration-553 residual note about `x.is_a?(TrueClass)` was WRONG: the is_a?
arm already folds it (`p(true.is_a?(FalseClass))` emits `(true == false)`), and
`test_bool_is_a_true_false` is a baselined PASS. The only corpus program with
that shape that is not PASS (`test_scalar_isa_dead_branch`) is REFUSED for an
unrelated reason (`Integer#[]` bit read).
