# 2026-11-12 — an ivar assigned a `yield` takes its call sites' block type

Item: `test/combinations_yield_ivar` (BUILDFAIL at iteration 948).

```ruby
class YieldRows
  attr_reader :got
  def each = (@got = yield)
end
bx = YieldRows.new
bx.each { [3.5, 1.5] }
bx.got.permutation(2) { |q| p q }
bx.got.permutation { |q| p q }
...
```

First error: `instance variable '@got' of YieldRows must be (SpValue | Nil), not
Array(Float64)`.

## Measurements

1. A normal `def each; @got = yield; end` emits `@got = sp_box(yield)` (the
   statement arm boxes a poly slot); the endless `def each = (@got = yield)`
   goes through the VALUE-position ivar arm, which does NOT box (it only calls
   `cr_emit_carrier_store`). Either way the slot is `SpValue?`.
2. The same program with a parameter instead of a `yield`
   (`def each(x) = (@got = x)` called `each([3.5, 1.5])`) already emits
   `@got : Array(Float64)?` and the write is the plain value — so the sole
   cause of the poly type is the analyzer's union over every yield site.
3. The read side cannot be boxed: `bx.got.permutation(2)` is emitted as
   `sp_nil_recv(bx.got(), "permutation").permutations(...)`; a boxed slot would
   need a combinatorial dispatch on `SpValue` whose elements would then have to
   print through Crystal's `p` (an `Array(SpValue)` prints as
   `[SpValue(...)]`, not `[3.5, 1.5]`). That is the parked boxed-container
   model.
4. Hand-patching the slot to `Array(Float64)?`/`Array(Int64)?` and the write to
   the plain `@got = yield` built, and the only remaining error was
   `undefined method 'permutation' for Array(Float64)`: Ruby's `permutation`
   with NO count and a block is `permutation(self.size)`, and Crystal names the
   method `permutations` (its no-arg form is the full-size iterator; the block
   form must be spelled `.permutations.each`).

## Landed

* `cr_scan_yield_ivar_types` (before every other pre-pass): for an ivar whose
  analyzer type is `TY_POLY` and whose every write in its class is a `yield` (or
  a `nil`), if every visible call site of the writing method passes a LITERAL
  block whose TAIL has the same concrete ARRAY type, the ivar type is set to
  that kind (`ivar_set_type`). Declaration, writes and reads then all agree, and
  the write stays the plain value.
* The combinatorial arm also claims `permutation` with no argument and a block,
  emitting `.permutations.each`.

Result: `test/combinations_yield_ivar` BUILDFAIL→PASS byte-identically. Manifest
delta is exactly that program; a 32-program `combin*`/`permut*`/`@x = yield`
subset reports that one transition and no other status change.

Residual (no corpus program): a slot whose call sites disagree (or that is
written by anything besides a yield/nil) keeps the poly refusal — the boxed
container model is still what a mixed wake-up would need.
