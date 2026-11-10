# 2026-11-10 — Ruby's exception cause chain

Item: M3, iteration 868. Frontier: the measured next rung of
`test_exception_reraise_not_own_cause` (iteration 867's finding).

## Measured

Crystal's `Exception#cause` is ALWAYS nil (probe: `begin; begin; raise "first";
rescue; raise "second"; end; rescue e; p e.cause` prints nil), while Ruby sets
the exception being handled as the new exception's cause. Two more probes:

- `rescue f` does NOT reliably assign a pre-declared outer local: at top level it
  does (`f = nil; begin; raise; rescue f; end; p f` prints the exception), but
  with an OUTER rescue binding the same shape leaves it nil. So the hoist from
  iteration 867 had to change shape.
- `f = <exception>; p f.message` inside a clause works (flow narrowing), and `f`
  is still the exception after the begin.

## Change

- A whole-program pre-pass (`cr_mentions_cause`) sets `uses_exc_cause`; then the
  prelude gains `module SpCause` (a `last` slot), `Exception#sp_cause` and the
  helpers `sp_raise(e)` (records the handled exception as the cause unless it IS
  the same object or one is already set — Ruby's own rule) and
  `sp_exc_cause(e)`.
- Every Kernel `raise`/`fail` arm routes the constructed exception through
  `sp_raise` (`cr_emit_raise_class_value`'s per-class arms too, and a new
  `raise <object>` fallback).
- Each rescue clause sets `SpCause.last` for its body and restores it in an
  `ensure` (the same shape `$!` already uses).
- `cause` reads on an exception-typed receiver go through `sp_exc_cause`; a CALL
  on a `cause` receiver asserts (Ruby raises NoMethodError on a nil cause).
- The iteration-867 hoist binds a TEMP and assigns the outer local
  (`f = _sp_rvN`) instead of relying on Crystal's clause binding.

## Result

- `test_exception_reraise_not_own_cause` BUILDFAIL→**PASS** (`true`,
  `[true, true]`, `ensure ran`, `[true, true]`, `["second", "first", 1]`).
- `test_exception_cause_safe_nav_message_override` REFUSED→**PASS** (the cause
  model unblocked a program that was refused on `cause`).
- Manifest delta 60 programs, all re-run through the corpus harness: no PASS
  regression (the third transition row is iteration 865's).

Counts at HEAD: PASS **1,786**, DIFF 32, EXITDIFF 2, BUILDFAIL **184**, REFUSED
**7,154**; **2,004** emitted programs (9,159 total). The next full run must
re-baseline for iterations 866–868.
