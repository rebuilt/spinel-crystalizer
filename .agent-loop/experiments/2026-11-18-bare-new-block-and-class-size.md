# A bare `new` with a block, and `size` on a maybe-nil program class

Item: `test/cmethod_bare_new_beside_yielding_instance_new` (BUILDFAIL at HEAD
`d0235bedf`, first error `'P.new' is not expected to be invoked with a block`).

## Hypothesis 1 -- the block is droppable

Ruby's `Class#new` passes its block to `initialize`. The program's class is

```ruby
class P
  def initialize = (@stack = [])
  def new       # an INSTANCE method of the same name, yields when given a block
    @stack.push(1)
    block_given? ? yield(self) : self
  end
  def self.fresh = new { |q| q.size }
end
```

so `P.fresh`'s bare `new` is `Class#new`; `initialize` never looks at the block.
Crystal's `Class#new` rejects a block outright.

Hand-patch (`/tmp/exp/iter38/prog2.cr`): drop the `do |q| … end` from
`def self.fresh`. The method builds and `P.fresh.class` answers `P`, as CRuby.
The instance-method call sites (`P.new.new { |q| … }`) keep their block and
still answer 11.

## Second seam found by the same patch

`p P.new.new.size` then crashed: `undefined method 'size' for an instance of P`
inside `sp_len_any`. The receiver is statically P, but `cr_call_may_nil` fires
for `a.new` (the tail's `yield self` may answer nil), so the union `size` arm
(KB `sp_len_any`, whose generic arm raises) claimed the call. `cr_user_method_ok`
was asked with `TY_POLY` only, so P's own `size` was invisible.

Hand-patch of the emitted line to `sp_nil_recv(P.new().new(), "size").size()`
(`/tmp/exp/iter38/prog3.cr`) answers `3 1 11 P`, byte-identical to CRuby.

## Change landed

1. `cr_ctor_ignores_block(g, recv)`: a `new` call whose receiver is a program
   class constant (or the class `self` of a class-method body) is emitted
   WITHOUT its block when the nearest program `initialize` along the emitted
   chain has no `yield`, no `block_given?` read and no block parameter, and no
   program `def self.new` exists. A class with no program `initialize` (a
   builtin ancestor's constructor: Hash's default block, Array's generator)
   keeps the block, so those shapes are untouched.
2. the `size`/`length` union arm now also asks `cr_user_method_ok` with the
   receiver's own `comp_ntype`, so a statically-typed program class that defines
   the name answers through its method (the normal path, which asserts a
   maybe-nil receiver exactly as Ruby raises on nil).

## Measurements

* manifest delta: exactly `test_cmethod_bare_new_beside_yielding_instance_new`
  (9,159 programs, 2,251 emitted -- the emitted SET is unchanged, so no other
  program's Crystal changed).
* targeted 57-program run (the target plus 56 baselined PASSes whose names
  mention new/ctor/init): 57 PASS, no other status change.
* gate green: agree=122 refuse=17 diverge=0; inventory unchanged (32 rows).

## Residual

`p P.new.new.size` still asserts through `sp_nil_recv` although the method cannot
answer nil without a block; that is the coarse `cr_call_may_nil` fact, not a
correctness gap (Ruby raises NoMethodError on nil there too).
