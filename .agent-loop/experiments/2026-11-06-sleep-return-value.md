# Kernel#sleep answers the Integer seconds slept (0 for a zero duration)

(iteration 778, 2026-11-06)

## Item

`test_sleep_return_value` (`undefined method '+' for Nil`): `sleep(0) + 5`,
`sleep(0.0)`.

## Measurement

Ruby's `Kernel#sleep` returns the Integer number of seconds slept (measured:
`sleep(0)` → 0, `sleep(0.0)` → 0, `sleep(0.1)` → 0, `sleep(1.0)` → 1); Crystal's
`sleep` returns Nil, so any value use (`+ 5`, assignment, an argument) failed to
build. The program covers bare, assigned, `Kernel.sleep`, `::Kernel.sleep`, and
both Integer and Float zero durations.

## Change

A call to `sleep` with one argument and no block — bare or through a
`Kernel`/`::Kernel` receiver — is emitted as `sp_sleep(arg)`. The helper sleeps
for `arg.seconds`, measures with `Time.instant`, answers the truncated elapsed
seconds (Ruby's measured behaviour), raises `ArgumentError: time interval must
not be negative` for a negative duration, and `TypeError: can't convert X into
time interval` for a non-Number.

## Result

Manifest delta 2 programs, both re-run: `test_sleep_return_value`
BUILDFAIL->**PASS**, byte-identical to CRuby; `test_sleep_poly_arg` held PASS.
No PASS regression, no new DIFF. Gate green (`JOBS=12`; manifest PASS, inventory
PASS at 32 rows, ledger agree=108 refuse=19 diverge=2). Counts at HEAD expected:
**PASS 1,687 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 230 / REFUSED 7,208**.
