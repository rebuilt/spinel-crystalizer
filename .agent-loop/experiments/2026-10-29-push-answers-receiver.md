# 2026-10-29 — push/`<<` answer the receiver (the assignment-as-operand sweep)

## The probe

Iteration 205's lesson was that an assignment-shaped emission must be
parenthesised when it is an operand. A related shape was checked the same way: a
*statement helper* used in value position.

```ruby
a = [1, "two"]
b = a.push(3)      # Ruby: b is the array
p b, a
c = (a << 4)       # Ruby: c is the array
p c, a
```

Before the fix: `b` and `c` were **nil** (the boxed-carrier store emitted
`sp_store_any(recv, x)`, which is `: Nil`), and the printed array was missing the
appended elements because the whole expression had been the store.

## Fix

The push/`<<` arm on a boxed carrier now emits

```crystal
recv.tap { |__spz0| sp_store_any(__spz0, x); }
```

`tap` evaluates the receiver once and answers it, which is Ruby's push return
value, and each argument is stored in order. This also restores the
multi-argument form (`push(a, b)`) that iteration 173 had fixed and a later
revert dropped: the old code emitted `sp_store_any(recv, a, b)` (three arguments
against a two-argument helper).

## Measured

- the probe above matches CRuby byte-for-byte;
- **172 baselined-PASS programs** that use `push(`/`<<` were re-run: **all 172
  PASS**;
- of the **46** programs whose emission the change touched, the **13** baselined
  PASS ones were re-run individually: **all 13 PASS**.

No new PASS was measured directly (the changed programs were already passing or
are refusals at an earlier seam); the value is that the shape is now correct
where Ruby returns the receiver — the probe is the oracle.

Expected adopted-relative counts unchanged: **PASS 1,053**, DIFF 71,
BUILDFAIL 319, REFUSED 6,496.
