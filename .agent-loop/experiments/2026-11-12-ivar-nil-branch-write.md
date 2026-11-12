# An ivar written a nil-branch conditional is nilable

Item (iteration 943, from 942's NEXT): declare an ivar nilable when one of its
`initialize` writes carries a nil branch, `test/poly_count_nilable_user_count`.

## Measurement (before)

`bin/spinel --target crystal test/poly_count_nilable_user_count.rb -S` emitted

```crystal
class Limits
  @count : Int64
def initialize(qty : String?)
  @count = if qty.nil?()
  nil
else
  sp_int_conv(qty)
end
```

and `crystal build` rejected the class: a slot pinned `Int64` written nil on
one path.  `cr_value_may_nil_static` (landed at 942 for the nil-storing hash
slot) already answers "this value may be nil" for `NK_IfNode`/`NK_UnlessNode`
with a nil/empty branch, but `cr_ivar_nilable_write` only recognised a literal
`NK_NilNode` and a nilable-parameter local read.

## Hypothesis

Adding the `cr_value_may_nil_static` test to `cr_ivar_nilable_write` widens
`@count` to `Int64?`, and the tail read of a nilable ivar already emits Ruby's
nil (no assert), so the program passes.

## Discriminating run

Hand patch of the emitted file (`@count : Int64` → `@count : Int64?`):
`crystal build` succeeds and the binary prints `2 / 3 / 4 / nil`, byte-identical
to CRuby.  So one condition is enough and no read-site change is needed.

## Change

`src/codegen_crystal.c`, `cr_ivar_nilable_write`: a write value for which
`cr_value_may_nil_static(g, val, 0)` holds makes the ivar nilable, exactly as a
literal nil does.  The function is reached through
`cr_ivar_gets_nilable_param`, which is gated to non-poly concrete-typed ivars, so
the boxed `SpValue` slot's nil handling is untouched.

## Result

Manifest delta is exactly one program, `test_poly_count_nilable_user_count`
(BUILDFAIL→PASS, byte-identical to CRuby).  Gate green.  A 3-program targeted
subset (the target, `test/ivar_write_tail_nullable_number`, `test/issue_3283`)
reports 2 PASS / 1 BUILDFAIL; the BUILDFAIL is the sibling measured at 942,
which still needs the parked nil-extension element read, not this arm.

Counts at HEAD: **PASS 1,870 / DIFF 32 / BUILDFAIL 119 / REFUSED 7,136**.

## Other candidate measured (not taken)

`test/cmethod_bare_new_beside_yielding_instance_new` (first error: `'P.new' is
not expected to be invoked with a block, but a block was given`).  The block is
Ruby-ignored by an `initialize` that never yields, so dropping it from
`P.fresh`'s bare `new` compiles — but the program then stops in
`p P.new.new.size`, where `.size` on a `P` receiver is routed through the
generic `sp_len_any` fallback (`undefined method 'size' for an instance of P`)
instead of the class's own `size`.  At least two rungs; recorded in STATE's
`## NEXT` residual so the next turn does not re-measure it.
