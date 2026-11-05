# `x.lazy` on a step enumerator, and a two-arg raise check (no source change)

Date: 2026-11-05 (iteration 677) — the one candidate implemented was measured,
gave no gain, and was reverted.

## 1. Dropping `.lazy` on a step enumerator (implemented, measured, REVERTED)

Crystal's iterators are lazy already and `Iterator#lazy` does not exist (probed:
`(1..).step(2).lazy` is `undefined method 'lazy'`). Ruby code of the shape
`n.step.lazy.map { … }.first(2)` (`test_step_noarg_boxed_recv`) therefore failed
at the `.lazy` call. A candidate in `cr_emit_call_special` dropped the call
when the receiver is a `step` call (emitting the receiver alone).

Measured: the `.lazy` error is gone, and the NEXT error is
`expected argument #2 to 'Iterator::MapIterator(StepIterator(Int64, …), Int64,
Float64).new' to be Proc(Int64, Float64), not Proc(Float64, Float64)` — the
receiver is a UNION of two StepIterator instantiations, and the block parameter
was annotated with one instantiation's element type. That is the per-kind /
member-list problem again (item 1 of the frontier), so the change bought
nothing and was reverted; the manifest delta was exactly that one program.

## 2. `raise SomeError, "msg"` (checked, already correct)

`raise ArgumentError, "boom"` inside `begin/rescue` emits
`raise(ArgumentError.new("boom"))` and prints `"boom"` / `ArgumentError` like
CRuby — the two-argument form with a CONSTANT builtin class already works. The
corpus's remaining `wrong number of arguments for 'raise'` program passes a
class VALUE through a local (`k = WidgetError; raise k, "one"`), i.e. the parked
class-value surface, not this arm.

## State

Tree at HEAD (`2b1f6a657`), gate green (manifest PASS, inventory PASS at 32
rows, ledger agree=107 refuse=19 diverge=2). Counts unchanged:
**PASS 1,583 / DIFF 32 / BUILDFAIL 275 / REFUSED 7,267**.
