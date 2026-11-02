# 2026-11-02 — `Integer#step`'s self-return and non-numeric step operand: measured and REVERTED

Iteration 506. `test_step_boxed_operands` is a BUILDFAIL whose first seam is
`f.step(3, "s") { }` (a String step operand). Three pieces were built and
measured; none could land without a new DIFF.

## Measured pieces

1. **The non-numeric step operand.** Ruby compares it with 0 and raises
   `ArgumentError: comparison of String with 0 failed`; Crystal's `step(by:)`
   rejects the type at compile time. A gated `sp_step_bad` helper emits the
   guaranteed raise. This part works (the program builds past the seam).
2. **`step` is self-returning.** Ruby's `Integer#step` with a block answers the
   RECEIVER (and the break value when the block breaks); Crystal's answers nil.
   Adding `step` to the self-return wrap's integer list alone was not enough: the
   keyword spelling (`step(by: w, to: 10)`) is claimed by a SPECIAL arm that runs
   BEFORE the wrap, so the wrap is never reached.
3. **Moving the wrap before the special arms** made it fire, but its
   `cr_emit_args` emits positional arguments, and Crystal's `Int#step` takes only
   keyword arguments (`wrong number of arguments for 'Int64#step' (given 2,
   expected 0)`).

A fourth attempt wrapped the step arm's own spelling in `tap`; it repeated the
block too often because the tap form has to re-emit the `by:` operand as well as
`to:` (Crystal's `step(to:)` defaults the step to 1), and the program's expected
values then did not match.

## Decision

Reverted: every route produces either a BUILDFAIL exposure or a new DIFF, and the
contract forbids the latter. The program keeps its baseline BUILDFAIL. Notes for a
later attempt: the wrap must be consulted by the keyword `step` arm (or the arm
must wrap itself), the wrapped call must keep the keyword operands (`to:` AND
`by:`), and a breaking block already propagates its value through Crystal's own
block, so only the no-break case needs `tap`.

## Result

No source change; tree at HEAD; manifest check green (1859 emitted / 7300
refused). Counts unchanged: **PASS 1,452**, DIFF **90**, BUILDFAIL **316**,
REFUSED **7,299**.
