# 2026-10-29 — a global `op=` must be parenthesised (+1 PASS)

## The measurement

Iteration 204 refused `$x op= v` as a **method tail** because the program
`test_gvar_opassign_value` answered 10 where Ruby says 8. With the tail allowed,
the emitted code named the real cause:

```ruby
$n = 5
y = ($n += 3) + 2      # Ruby: y = 10, $n = 8
```

```crystal
y = SpGlob.n = SpGlob.n.not_nil! + 3_i64 + 2_i64   # $n became 10
```

The assignment was emitted **unparenthesised**, so the surrounding `+ 2` folded
into its right-hand side. (The method-tail case was a red herring: `def tick;
$count += 1; end` was emitted correctly all along.)

## Fix

```crystal
(SpGlob.n = SpGlob.n.not_nil! + 3_i64)
```

and the tail restriction is removed.

## Result

`test_gvar_opassign_value` **PASSes** — its tail, call-argument and
inline-expression cases all agree, as do the other numeric operators, the Float
slot and the String `$log += s` form.

The 180 programs that mention a global: **6 PASS / 4 BUILDFAIL / 170 REFUSED,
0 DIFF**. `$x &&= v` and poly op-assign stay refused; the honesty canaries in
`scripts/crystal_difference_test.sh` use `$x &&= 1`, which is still outside the
subset.

Expected adopted-relative counts: **PASS 1,053**, DIFF 71, BUILDFAIL 319,
REFUSED 6,496.
