# A constant index read of a `Math.lgamma` result carries its element type (1 BUILDFAIL->PASS)

## Hypothesis

`test_issue_3016` stores `r = Math.lgamma(x)` and reads `r[0].finite?`. The
emitter builds the pair as a two-element Array, so `r[0]` is
`Float64 | Int32`; `finite?` exists on Crystal's Float but not on Int (Ruby's
Integer#finite? is true). The index is statically 0 (the log, a Float) or 1
(the sign, an Int), so a constant-index cast is exact.

## Experiment

Emitted and built the program after the lgamma-sign fix: `undefined method
'finite?' for Int32 (compile-time type is (Float64 | Int32))`. Hand-patching
`r[0]` to `r[0].as(Float64)` (and `r[1]` to `.as(Int32)`) built and answered
byte-identically to CRuby (five pole lines plus the three `finite?` pairs).
The first attempt keyed on a SINGLE write failed because the program assigns
`r` three times, so the helper accepts a local whose every write is a
`Math.lgamma` call.

## Change

`cr_lgamma_index_ty` recognises a constant-index read (0 or 1) of a local whose
every write value is `Math.lgamma` on the `Math` constant, and the index-read
arm appends `.as(Float64)` / `.as(Int32)` for it (after the existing literal
cast).

## Measurement

Manifest delta is exactly two programs: `test_issue_3016` BUILDFAIL->**PASS**
and `test_math_poly_arg_unbox` (another lgamma user) holds PASS. No PASS
regressions, no new DIFF. `bash scripts/crystal_agent_gate.sh`: green
(inventory 32 rows; ledger agree=108 refuse=19 diverge=2).

## Conclusion

One BUILDFAIL->PASS. HEAD: PASS **1,718** / DIFF 32 / BUILDFAIL **213** /
REFUSED 7,194.
