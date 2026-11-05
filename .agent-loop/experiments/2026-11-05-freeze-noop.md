# `x.freeze` on an immutable String is a no-op (2 REFUSED→PASS)

Date: 2026-11-05 (iteration 684)
Item: the survey's per-name refusal `freeze` (84 programs), taken at the shape
the emitter can already prove unobservable.

## Measurement

`freeze` was refused by the "not available on this receiver" gate
(`method 'freeze' is not available on this receiver`). In this model an IMMUTABLE
String cannot be mutated in place — mutation goes through the mutable `SpStr`
handle or is refused — so the frozen bit is unobservable except through
`frozen?`, and a program containing a `freeze` call already gets `frozen?`
refused for a String/Range/Regexp receiver (iteration 480's deliberate split).
The probe confirms the wiring: `s = "ab".freeze; p s` emits, then `s.frozen?`
keeps its refusal.

## Change

`cr_emit_call_special`: a zero-argument `freeze` on a definite immutable
String / Integer / Float / Symbol receiver (not an `SpStr`, not a user method)
emits its receiver unchanged. A mutable `SpStr` receiver keeps the refusal, since
Ruby's `FrozenError` on a later mutation is not modelled.

## Validation

* Manifest delta is exactly 2 programs; both emitted and run, both
  **REFUSED→PASS**: `test_frozen_string_global_survives_gc` and
  `test_string_dedup_frozen_self`. **0 PASS regressions**, no exposures.
* Gate green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2).

Counts at HEAD: **PASS 1,588 expected / DIFF 32 / EXITDIFF 2 / BUILDFAIL 272 /
REFUSED 7,265**.
