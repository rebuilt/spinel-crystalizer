# Range#exclude_end? through a poly/union receiver (1 BUILDFAIL->PASS)

## Hypothesis

`test_poly_range_exclude_end` calls `exclude_end?` through a method whose
parameter is inferred `Range | Integer` (`def g(r) = r.exclude_end?`, called
with `[1..2, 0][0]`). Crystal instantiates the method per argument type, so the
Integer instantiation has no `excludes_end?` at all, and the emitted call fails
to build (`undefined method 'excludes_end?' for Int64`).

## Experiment

Emitted/build reproduced exactly that error. Hand-patching `g` to
`if r.is_a?(Range) then r.excludes_end? else raise NoMethodError.new(...)` built
and answered CRuby byte-for-byte (the Range answers for the four Range calls,
and the Integer call raises the rescued NoMethodError).

## Change

`cr_emit_call_special` gains a zero-argument `exclude_end?` arm for a
POLY/unknown receiver: a single-evaluation `case` answers the Range arm
(`excludes_end?`) and raises Ruby's NoMethodError naming the runtime class
otherwise (Integer -> "Integer"). A definite Range keeps the plain translation
(`excludes_end?`), and a program method of the name keeps the ordinary path.

## Measurement

Manifest delta is exactly one program: the target BUILDFAIL->**PASS** under the
corpus oracle. No PASS regression, no new DIFF.
`bash scripts/crystal_agent_gate.sh`: green (inventory 32 rows; ledger
agree=108 refuse=19 diverge=2).

## Conclusion

One BUILDFAIL->PASS. HEAD: PASS **1,727** / DIFF 32 / BUILDFAIL **205** /
REFUSED 7,193.
