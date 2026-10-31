# Iteration 381: a one-sided Range keeps Crystal's spelling (neutral, correctness)

## Hypothesis

`test_case_nilable_int_subject` fails inside Crystal's own `Range#includes?`
(`range.cr:280`, `undefined method '>=' for Nil`). The emitter wrote a
beginless range's missing bound as a literal `nil` (`nil..1_i64`), which gives
the Range a nilable begin type; Crystal's stdlib asserts on it.

## Experiment

The RangeNode arm now omits a missing bound (`..1_i64`, `9_i64..`), exactly the
spelling the C backend's probes and Crystal 1.21 accept. A direct probe confirms
`(..1).includes?(2)` and `(2..).includes?(5)` work.

## Result

37 programs change (every program with a one-sided range), and a targeted run
over exactly those shows **no status change at all**: 30 PASS held, 2 DIFF
unchanged, 5 BUILDFAIL unchanged. The change is a correctness fix for the
emitted type, not a corpus gain.

The target program still fails, now for a different reason: a `case` over a
NILABLE subject with a Range label emits `when (..1_i64)` on `Int64?`, and
Crystal's `Range#===`/`includes?` cannot take a nilable value at all (`value >=
begin_value` on `Int64?`). That lowering (a nil-guard around the range test, the
shape the test's comment describes) is the next step.

No regression, no new DIFF. Full gate: GATE: green.

## Conclusion

One-sided ranges are spelled the way Crystal types them; the nilable-subject
case lowering is recorded as the follow-up.

Counts hold: PASS 1,262, DIFF 66, BUILDFAIL 291, REFUSED 6,318.
