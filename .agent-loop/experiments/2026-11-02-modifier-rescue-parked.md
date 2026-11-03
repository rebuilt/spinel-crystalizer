# 2026-11-02 — modifier `rescue` catches StandardError only: measured and PARKED

Iteration 520. Frontier item: `test_modifier_rescue_standard_error` (a DIFF), where
`(raise(NotStd, "x") rescue "should-not-catch")` swallows a subclass of
`Exception` — Ruby's modifier rescue catches StandardError and its descendants
only.

## What was built

The modifier form emits `(begin <expr> rescue _sp_rm <fallback> end)` (a
catch-all), so the fix is a re-raise guard at the top of the handler —
`raise _sp_rm unless sp_std_error?(_sp_rm)` — with `sp_std_error?` answering false
for a user class whose RUBY ancestry is not under StandardError (Exception,
ScriptError, SystemExit, SignalException, ...). The guard and helper were written
gated on "the program defines a NON-StandardError exception class AND has a
modifier rescue", so the blast radius is tiny.

## Why it was reverted

The emitter cannot answer the ancestry question: **every user exception class has
the same Crystal base** (`cr_exception_superclass` maps `Exception` and
`StandardError` alike to `Exception`), and `ClassInfo.parent` is **-1 for a
BUILTIN parent**, so the Ruby parent NAME is not reachable from the emitter
(`comp_super_name` resolves METHOD supers, not class parents). The guard therefore
never fired and the program stayed a DIFF.

## Unblock (parked in BLOCKERS.md)

Record the Ruby parent name on `ClassInfo` for a builtin parent (the analyzer
already parses it) — or a boolean `std_error_lineage` — then emit the guard and
`sp_std_error?`, measuring this program plus the bare-`rescue` PASS subset.

## Result

No source change; tree at HEAD; manifest check green (1873 emitted / 7286
refused). Counts stand: **PASS 1,466**, DIFF **88**, EXITDIFF 2, BUILDFAIL **317**,
REFUSED **7,286**.
