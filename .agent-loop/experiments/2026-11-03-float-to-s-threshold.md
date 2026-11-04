# 2026-11-03 — the float `to_s` shim learns Ruby's fixed-vs-scientific rule (1 DIFF→PASS)

## Item

`test_float_to_s_fixed_1e15` (the residual named at iteration 569): Ruby prints a
16-digit fractional value in plain decimal where Crystal goes scientific.

## Measured first (CRuby, 24 values)

```
FIX 100000000000000.0        FIX 4503599627370495.5     EXP 9.007199254740992e+15
EXP 1.0e+15                  FIX 1234567890123456.8     EXP 1.234567890123456e+15
EXP 1.5e+15                  EXP 1234567890123456.0     EXP 1.0e+16 / 1.0e+17
FIX 123456789012345.6        FIX 0.0001                 EXP 1.0e-05 / 1.5e-05
```

The rule that fits every row (in dtoa terms — `digits` the shortest round-trip
digits, `decpt` the decimal-point position):

```
scientific iff decpt < -3 || decpt > 16 || (decpt == 16 && ndigits <= 16)
```

i.e. below 1e-4 goes scientific; at/above 1e16 goes scientific; and a 16-digit
integer part goes scientific UNLESS it carries fractional digits
(`4503599627370495.5` fixed, `1234567890123456.0` scientific).

## Landed

The gated `struct Float64` shim from iteration 569 now derives `digits`/`decpt`
from Crystal's own shortest text (strip leading zeros adjusting `decpt`, strip
trailing zeros), applies the rule, and renders either form Ruby's way (fixed:
zero padding for `decpt <= 0`, `digits` + zeros + `.0` when `decpt >= nd`, else a
split at `decpt`; scientific: `d.dd…e±NN` with at least two exponent digits). It
also keeps `-0.0`, `Infinity` and `NaN` verbatim.

## Measured

The 24-value probe is byte-identical to CRuby (including `-0.0`, `1e-320`,
`1.0/3.0` and `/`-th boundary cases). Manifest delta is the same 81 programs; all
were re-run through the corpus harness: **`test_float_to_s_fixed_1e15` DIFF→PASS**
(and `test_interp_single_buffer` also reads DIFF→PASS against the adopted
baseline, having landed at 569), **0 regressions**. Both inventory rows are owed.
