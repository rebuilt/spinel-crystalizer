# A numeric `==` delegates to the other operand's `==`

Date: 2026-11-01 (iteration 455). Frontier: the fixable DIFF row
`test_primitive_eq_user_class`.

## Question

The program compares primitives with user-class instances in both directions.
One line differed:

```ruby
class Wrapper
  def initialize(v); @v = v; end
  def ==(other); @v == other; end
end
puts 5 == Wrapper.new(5)     # CRuby: true, the backend: false
```

The emitted form was `5_i64 == Wrapper.new(5_i64)`, and Crystal's `Int#==` is
false for a non-number.

## Measurement

CRuby's `Integer#==` is `rb_equal(other, self)` for a non-Numeric operand: it
calls the OTHER operand's `==` with the integer. `Float#==` does the same. So
`5 == w` is `w == 5`, which is the user's method and answers true.
`String#==`, `Symbol#==` and `nil#==` do NOT delegate (they answer false /
identity), and this program's String/Symbol/nil lines already agreed.

The delegation spelling is also what makes the sibling `Box` class safe: its
emitted `==` parameter is narrowed (`other : (String | SpStr)?`, because a call
site passes a mutable String), so Crystal resolves `box == 5` to `Object#==`
(false) — the same answer the class's own narrowing gives, and exactly what
Ruby's `Box#==(5)` answers through `other.is_a?(Box)`.

## Implementation

`cr_emit_binop`'s comparison block: `==`/`!=` with an Int/BigInt/Float receiver,
a user-object argument and a side-effect-free receiver (an integer/float
literal or a local read, so swapping the evaluation order is unobservable) is
emitted as `(<arg>) == (<recv>)`. A program-defined operator on the primitive
keeps its path.

## Result

Manifest delta is exactly 1 program. The targeted run gives
`test_primitive_eq_user_class` DIFF→**PASS**, byte-identical to CRuby on all
50 lines (both directions, every primitive, and `!=`). No PASS regression, no
new DIFF. Gate green (inventory unchanged -- the row stays until the next full
run -- ledger agree=107 refuse=19 diverge=2).

Expected at HEAD: **PASS 1,396**, DIFF **94** (4 fixable), BUILDFAIL 320,
REFUSED 7,347.

Not modeled (unchanged): a program whose user `==` narrows its parameter would,
in Ruby, still receive the primitive; the emitted delegation then answers
through `Object#==` instead. No corpus program distinguishes the two.
