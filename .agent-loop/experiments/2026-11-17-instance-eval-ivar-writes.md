# instance_eval/instance_exec: ivar WRITES in the rebinding block

## Hypothesis

The arm refuses any block containing `NK_InstanceVariableWriteNode`
(`codegen_crystal.c` ~29346). The sibling read path already spells a read as
`<temp>.sp_ivar_get(:"@x")` through the receiver class's generated per-class
helper. The write side can use the existing per-class `sp_ivar_set`
(landed for `instance_variable_set`, iteration 785/914):

```crystal
def sp_ivar_set(name : Symbol, val : SpValue) : SpValue
  case name
  when :"@x" then @x = sp_unbox_i(val)
  ...
```

so an accepted write emits `<temp>.sp_ivar_set(:"@x", sp_box(<value>))`, and a
VALUE-position write answers the assigned value through a temp.

What must stay refused (measured against the three targets):

* a NEW ivar (`test/instance_exec_dynamic_ivar.rb`: `@w`/`@s` are declared by
  no method) — Crystal's ivars are static, so Ruby's dynamically created slot
  cannot be spelled;
* a value whose kind does not agree with the declared slot (the per-class
  writer unboxes with the slot's own function), e.g.
  `test/instance_eval_ivar_table_write.rb`'s `@t = [[1.5], "x"]` into
  `Array(Array(Float64))`.

## Measurement

`SPINEL_CRYSTAL_WHYS=1 bin/spinel --target crystal test/<f>.rb -S` -- see the
turn's transcript. All three targets refuse at the arm's generic message;
`instance_eval_ivar_table_write` additionally refuses on the narrowed poly ivar
(`an instance variable with a poly/unknown type`) which is an analyzer-side
narrowing of `State#@t`, not the block write.

## Result

Only `test/instance_eval_nil_write_result.rb` can gain: it writes `@x = nil`
into a declared `Int64` slot of the receiver, which needs the nilable widening
plus no read of that slot inside a rebinding block (see the landed gate).
