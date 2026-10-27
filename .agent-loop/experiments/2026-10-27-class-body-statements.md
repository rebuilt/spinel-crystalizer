# 2026-10-27 — class-body statements: the refusal is ordering, and the family is elsewhere

The largest refusal families in the corpus (emit logs, 7,939 programs):

```
756  an instance variable with a poly/unknown type
448  a side-effecting statement in a class/module body
381  keyword/rest parameters
261  a yielding method with a call on a poly (union) receiver
```

## Attempt: class-body statements (448)

The refusal exists because the emitter hoists type information before top-level
code, so a class-body statement could run out of order. A narrow allowance was
implemented: a class/module body statement that is a call on a CONSTANT (a
module/class method) with no block and no local/ivar read in its arguments is
emitted in place (Crystal executes class-body code at definition time, in order —
probed with `class A; puts "x"; end`).

## Measurement

- `test/bare_arg_in_module_body` now emits past its `M.use(h)` class-body call
  and refuses at the NEXT statement: `puts M.use(M.h)` — "method 'h' is not in
  the Crystal subset" (the bare-call inference the test's own comment calls
  orthogonal).
- The emission manifest changed for **zero** emitted programs: no program that
  reaches emission has such a class-body call (they are all already refused for
  one of the other families).

So the allowance is inert today: it widens the accepted subset without a single
verified program. Reverted.

## Conclusion

The class-body family is not the cheap win it looks like; each member is blocked
by a second refusal. The real weight is the **poly/unknown ivar** family (756),
which is the boxed-value model, and **keyword/rest parameters** (381), a language
feature. Both are deliberate representation work.

Tree clean; fast gate green; counts unchanged (952 / 302 / 6,612 expected).
