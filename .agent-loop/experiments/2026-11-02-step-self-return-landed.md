# 2026-11-02 — `Integer#step` self-return + non-numeric operand lands (+2 PASS)

Iteration 507. Retried `test_step_boxed_operands` with the notes iteration 506
left, and the second affected program (`test_yield_block_tail_num_iter`, a DIFF)
came along with it.

## Change (two pieces in the numeric `step` arm)

1. **Non-numeric STEP operand** — Ruby compares it with 0 and raises
   `ArgumentError: comparison of String with 0 failed`; Crystal's `step(by:)`
   rejects the type at compile time. A gated `sp_step_bad` emits the raise.
2. **Self-return** — Ruby's `Integer#step` with a block answers the RECEIVER,
   Crystal's nil. The generic self-return wrap cannot be used here (it re-emits
   the raw POSITIONAL arguments, which Crystal's `Int#step` rejects with
   `given 2, expected 0`), so the arm wraps its OWN keyword spelling:
   `(t = recv; t.tap { |tb| tb.step(to: X, by: Y) { block } })`, with BOTH
   keywords re-emitted. Only a block that cannot BREAK takes the wrap — a
   breaking block already propagates its value through Crystal's own block,
   which is why the plain spelling stays for those.

## Result

- `test_step_boxed_operands` BUILDFAIL→**PASS**;
- `test_yield_block_tail_num_iter` **DIFF→PASS** (it was a `yield-value` DIFF
  whose submitted `step` value answered nil).

Manifest delta is exactly those two programs (both changed, neither regressed).

The DIFF→PASS one leaves a **stale inventory row**
(`test_yield_block_tail_num_iter  yield-value  structural`): the inventory is
checked against `test/crystal_corpus_baseline.txt`, which still records the
program as DIFF until the driver's next full run re-baselines it, so the row is
removed at that adoption (the iteration-326/327 precedent). Removing it now makes
`crystal_diff_inventory.sh` report an unclassified DIFF.

Gate green (`JOBS=12`: build, refusal gate, emission manifest regenerated with
those two rows, DIFF inventory, ledger agree=107 refuse=19 diverge=2).

Expected at HEAD: **PASS 1,454**, DIFF **89**, BUILDFAIL **315**, REFUSED
**7,299**.
