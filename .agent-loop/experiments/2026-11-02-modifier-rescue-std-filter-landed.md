# 2026-11-02 — modifier `rescue` catches StandardError only (DIFF→PASS)

Iteration 521. Retry of the item iteration 520 parked: the blocker there was that
the emitter could not answer a user class's RUBY ancestry.

## How the blocker fell (emitter-only)

`ClassInfo.parent` is -1 for a BUILTIN parent, but the class's own declaration is
in the AST: `cr_class_ruby_parent` reads the `class X < Parent` header's
`superclass` ref (walking a constant PATH to its last segment) and falls back to
the indexed parent for a user class. `cr_class_non_std_exc` then walks that chain
and answers whether it is under one of Ruby's non-StandardError roots (Exception,
ScriptError, SyntaxError, LoadError, NotImplementedError, NoMemoryError,
SystemExit, SignalException, Interrupt, SystemStackError, SecurityError, fatal).
No analyzer change was needed.

## Change

- `cr_program_non_std_exc` + a pre-scan gate: the filter is emitted only when the
  program defines a NON-StandardError exception class AND contains a modifier
  `rescue` — so exactly one program in the corpus is touched.
- The modifier-rescue arm re-raises a non-StandardError exception at the top of
  its handler: `raise _sp_rm unless sp_std_error?(_sp_rm)`, and the gated
  `sp_std_error?(e)` returns false for each such user class.

## Result

`test_modifier_rescue_standard_error` **DIFF→PASS** (Ruby's `rescue NotStd => e`
still catches it; the modifier form no longer does). Manifest delta is exactly that
one program, verified PASS by the subset run.

Its inventory row is OWED (the baseline still records the program as DIFF; the row
is removed at the next adoption, when the run re-baselines).

Gate green (`JOBS=12`: build, refusal gate, emission manifest regenerated with that
one row, DIFF inventory, ledger agree=107 refuse=19 diverge=2).

Expected at HEAD: **PASS 1,467**, DIFF **87** (1 row owed), BUILDFAIL **317**,
REFUSED **7,286**.
