# Integer#divmod's Array shape (iteration 279)

## Hypothesis

Ruby's `Integer#divmod` answers an Array `[q, r]` with floor division; Crystal's
`Int#divmod` answers the same pair as a Tuple, which `inspect` renders `{q, r}`
and which a masgn treats as a tuple. `test_tuple_inspect` (a sole-obstacle
`divmod` program) uses `.inspect` on the result.

## Probe

Crystal's integer `divmod` matches Ruby's floor pair (probed):

```
7.divmod(3)   -> {2, 1}     CRuby [2, 1]
-7.divmod(3)  -> {-3, 2}    CRuby [-3, 2]
7.divmod(-3)  -> {-3, -2}   CRuby [-3, -2]
```

and `.to_a` makes it the Ruby Array, so `.inspect`, `p` and masgn all agree.
`Float#divmod` is a different rounding rule (CRuby's flodivmod) and stays
refused.

## Result

The arm emits `recv.divmod(arg).to_a` for an Integer receiver and an Integer
argument (a user-defined `divmod` keeps its own path). Measured over all 32
corpus programs mentioning `.divmod(`:

```
REFUSED -> PASS  test_tuple_inspect
```

No other transition, no PASS lost. Manifest delta is exactly that program.
Expected at HEAD: **PASS 1,152**, DIFF 57, BUILDFAIL 318, REFUSED 6,410.
