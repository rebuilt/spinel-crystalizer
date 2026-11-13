# Bool `&`/`|`/`^` answer from the operand's truthiness (iteration 953)

Item: `test/bool_local_bitwise_op_assign` (the singleton the
`20261112-160724` survey named). At the 952 HEAD it is BUILDFAIL:

```
expected argument #1 to 'Bool#&' to be Bool, not Nil
```

## Hypothesis

Ruby's `TrueClass#&`/`#|`/`#^` and `FalseClass#&`/`#|`/`#^` are not Crystal's
`Bool#&`/`#|`/`#^`: they answer from the OPERAND's truthiness, so a nil, a String
or a number is a legal operand. `^` was the open question (the handoff warned
it might keep a Bool-only rule), so it was probed with the rest.

## Probe (CRuby 4.0.9)

```
ruby -e 'p(true ^ nil); p(true ^ 1); p(false ^ nil); p(true ^ "s");
        p(true & 1); p(false | "s"); p(true & nil); p(nil & true)'
# true, false, false, false, true, true, false, false
ruby -e 'p(nil ^ true); p(nil | true); p(nil ^ nil)'
# true, true, false
```

Every one of the three operators is the truthiness rule on both receivers:

- `true & x`  -> `x ? true : false`;  `false & x` -> `false`
- `true | x`  -> `true`;              `false | x` -> `x ? true : false`
- `true ^ x`  -> `x ? false : true`;  `false ^ x` -> `x ? true : false`

All three are exactly `recv OP sp_truthy(x)` with Crystal's own `Bool`
operators, because `sp_truthy` already maps every kind to Ruby's truthiness
(`Bool` -> itself, `Nil` -> false, anything else -> true). `^` therefore does
NOT keep a Bool-only rule.

## Cheapest discriminating program: hand-patched emitted Crystal

`bin/spinel --target crystal test/bool_local_bitwise_op_assign.rb -S` emitted

```
e = true
e = e & nil            # Bool#& rejects Nil
g = g | "s"
h = h & (calls += 1_i64
false
)
```

The patch wraps the two offending operands in `sp_truthy(...)` (and adds the
helper block) and nothing else. `crystal build --release` succeeded and
`diff -u ref.out got.out` against `ruby test/bool_local_bitwise_op_assign.rb`
was **empty** -- byte-identical, including `[false, 1]` for the
side-effecting operand `(calls += 1; false)`.

The `(calls += 1; false)` operand needs no wrap: its analyzer type is Bool and
Crystal's parenthesised sequence takes the last expression's type, so the
native `&` already accepts it. The helper argument is evaluated once either
way.

## Implementation

`cr_bool_bitop_truthy(g, op, recv_ty, arg)` claims `&`/`|`/`^` when the
receiver is statically `TY_BOOL` (so neither `NilClass` arm is possible) and
the operand is not a definite Bool, or is a Bool read that may be nil at run
time (emitted `Bool?`, which Crystal's `Bool` operators also reject). It is
used at the two emission sites:

- the plain-binop fallback of `cr_emit_call_special` (the `a & x` expression);
- the `NK_LocalVariableOperatorWriteNode` "no compound form" arm (the
  `a &= x` statement).

Both emit `sp_truthy(<operand>)` and set `uses_truthy_pred`, the existing
gate for the helper (so a program that never needs it is unchanged).

A nilable BOOL receiver (`Bool?`, Ruby's `NilClass#&` -> false) is NOT claimed:
it keeps its build error. Recorded as a residual.

## Result

Manifest delta is exactly `test_bool_local_bitwise_op_assign`, which goes
BUILDFAIL -> PASS. No other corpus program emits a Bool-receiver bit operator
with a non-Bool operand, so the change cannot move anything else.
