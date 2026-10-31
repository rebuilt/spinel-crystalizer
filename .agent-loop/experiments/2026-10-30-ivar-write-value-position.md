# An ivar assignment in value position (iteration 306)

## Hypothesis

The fresh sole-obstacle survey lists `InstanceVariableWriteNode` for 19
programs, and the first one is the endless-method idiom
`def initialize(x) = (@x = x)`: the emitter has no ivar-write case in
`cr_emit_expr`, so a parenthesised assignment used as a body value is the
generic kind refusal. Ruby's answer is the assigned value (the same shape
iteration 274 solved for a LOCAL).

## Change

An `NK_InstanceVariableWriteNode` case in `cr_emit_expr` emits `(@x = value)`
for the two shapes the local arm measured — a parenthesised body value, and a
call argument — and refuses everything else. A class-method/top-level ivar keeps
its existing refusal (`cr_refuse_ivar_context`).

## Result

Measured over the 19 programs whose emission changed:

```
REFUSED -> PASS       4   (array_new_fill_rooted, kernel_integer_true_message,
                           nested_ensure_self, scalar_builtin_call_receiver_widens)
REFUSED -> BUILDFAIL 14
REFUSED -> DIFF       1   (string_array_uplus_param)
```

The 14 are the next gap behind the idiom (a boxed reader/store, a chained
write, a yielding new); the DIFF is a `+"..."` parameter shape. No PASS lost;
the gate is green. Expected at HEAD: **PASS 1,204**, DIFF 57, BUILDFAIL 347,
REFUSED 6,331.
