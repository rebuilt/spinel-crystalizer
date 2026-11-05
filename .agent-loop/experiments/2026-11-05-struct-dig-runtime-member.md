# Struct `dig` with a run-time member name, and a boxed intermediate (1 REFUSED→PASS)

Date: 2026-11-05 (iteration 725).

## Frontier item

The 724 exposure `test_dig_recv_hold_rest`'s next seam:
`undefined method '[]' for Int64 (Array(String) | Int64)` in the STRUCT dig arm,
which emits `recv[key0][key1]…` — the struct's `[]` answers the UNION of its
members' types, so the next index cannot compile (and a run-time member name has
no single member to select).

## Implemented

In the Struct `dig` arm:

* a member named by a LITERAL symbol is read through its own getter
  (`recv.a`), so the following indexes see the member's CONCRETE type;
* a member named at RUN TIME (or a literal member followed by an index) is
  walked through `sp_dig_step`, which dispatches on the value's own kind at run
  time (Array/Hash index; anything else is Ruby's TypeError), still inside the
  arm's `begin … rescue nil` wrapper.

`sp_dig_step` also unboxes an intermediate: `x = x.raw if x.is_a?(SpValue)` and
`x = x.val if x.responds_to?(:val)` — a struct member read out of the generic
`[]` arrives as an SpValue holding an SpBox, which is exactly the value Ruby
would index.

## Result

`test_dig_recv_hold_rest` REFUSED→**PASS**, byte-identical to CRuby (all seven
loops print 0, including the run-time-member loop and the struct member named
`@a`). Manifest delta 17 programs (every program using `dig` shares the runtime
helper text, plus the struct arms); the targeted 17-program run reports **15
PASS** with the others at their baseline status — no PASS regressions, no new
DIFF.

Gate: the full `crystal_agent_gate.sh` at `JOBS=12`.
