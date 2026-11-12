# A POLY local's ordered comparison keeps its operator's object answer

Item: `test/poly_user_relop_object_result` (BUILDFAIL since iteration 923's
re-measurement).

```ruby
class Img
  def >(o) = Img.new(@v > o ? 255 : 0)
end
def mk(x) = x > 2 ? Img.new(x) : [x]
a = mk(5)
p (a > 3).v            # 255
p b == Img.new(5)      # true
```

## Hypothesis

`a` is a TY_POLY local bound from a call, so Crystal types it
`Img | Array(Int64)` and `Array(Int64)#>(Int64)` does not resolve (the
`Comparable(T)#>(T)` overload demands an `Array(T)` operand). The existing
`sp_rel_any` gate deliberately skipped a TY_POLY local: its class arm guards the
operand with `y.is_a?(ReceiverClass)`, which refuses the scalar `3` that
`Img#>(o)` is written to accept. So two pieces are needed: claim the poly local,
and let an arm whose operator parameter is UNTYPED take the operand as Ruby's
method does.

## Measurement

Hand patch of the emitted `.cr` (no source change) first:

- `a.not_nil! > 3_i64` -> `sp_rel_any(a.not_nil!, 3_i64, ">")`: compiles but
  prints `comparison of Img with Integer failed` (the class arm's
  `if y.is_a?(Img)` guard fails).
- dropping that guard for the `Img` arm gives the CRuby answer byte-identically
  (255 / 0 / 255 / true). `sp_rel_any` is generic, so Crystal specializes it per
  call site: with `x : Img | Array(Int64)` the `when Int`/`Float`/`String` arms
  are eliminated and the answer type is `Img` (so `.v()` resolves); the `Array`
  member reaches the helper's `else`, which raises Ruby's
  `undefined method '>' for an instance of Array` (probed live).

## Change

- `cr_is_poly_local()` (a plain local the analyzer left TY_POLY, not a
  parameter/block parameter) joins the `sp_rel_any` gate.
- The class arm drops its `if y.is_a?(<class>)` guard when EVERY emitted
  operator of that class has an untyped (POLY/UNKNOWN) parameter; a mixed family
  keeps the conservative guarded shape.

## Result

Manifest delta is exactly 5 programs, all re-run through the corpus harness
(5 PASS): the target BUILDFAIL->PASS, `test_exc_stack_window_cleared` (a
poly-local `>` now dispatched), and three programs whose helper text changed
(`test_call_plan_poly_operator_override`, `test_chunk_slice_float`,
`test_time_cmp_nilable_operand`). No new DIFF. Gate green.

Residual (no corpus program): an untyped operator called with a NIL operand now
reaches its own body instead of raising the guard's ArgumentError; both are
ArgumentError, the message names the body's operand.
