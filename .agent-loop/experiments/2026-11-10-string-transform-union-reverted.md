# 2026-11-10 — String transforms on a union receiver: measured, reverted

Item: iteration 854. Frontier item (2) of iteration 853's list: the same
splat/union shape for the other String-family arms (`strip`/`delete`/`center`/
`tr_s`/…). No source change landed.

## Measured

`test_boxed_transform_poly_answer` binds `x = ARGV.size > 0 ? 1 : s` (an
`Int64 | SpStr` union) and calls `x.strip`, `x.center(14, "*")`, `x.b`,
`sp_case_op0(x, "swapcase")`, `x.delete("-")`, `x.squeeze`, `x.tr_s("x","y")`.
Two measured facts block a name-keyed helper:

- Crystal's String has **no `swapcase`, no `chop` and no `tr_s`** (the same
  reasons the emitter has dedicated arms for them elsewhere), so those names
  cannot ride a simple `case name` dispatch; `center`/`delete` need their own
  arities.
- The union itself is not recognised: `x` is a ternary-bound local, and
  `cr_value_emitted_union` only knows `union_locals` pins and mixed-literal
  reads. Teaching it an IfNode arm (two branch values of different concrete
  types) made the three other affected programs re-emit and REGRESSED
  `test_identity_conditional_poly_arms` PASS→REFUSED, because the extra union
  fact changed which arms fire. Reverted.

A zero-arg-only core helper (`strip`/`squeeze`/`upcase`/`downcase`/
`capitalize`/`reverse`/`chomp`/`b`) was also measured: no corpus program needs
only those on a union, so it gains nothing.

## Conclusion

The String-transform-on-a-union family needs (a) a per-method arity/spelling
table including `swapcase`/`chop`/`tr_s` spellings and (b) a union fact for a
ternary that does not disturb the other arms. Both are recorded as the next
item. Counts unchanged: **PASS 1,772 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 196 /
REFUSED 7,157**.
