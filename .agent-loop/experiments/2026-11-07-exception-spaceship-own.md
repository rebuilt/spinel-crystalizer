# Exception#<=> when a program exception class defines its own (1 BUILDFAIL->PASS)

## Hypothesis

`test_object_spaceship_exception_own_cmp` rescues `NilErr < StandardError` into
`e` and prints `e <=> e`. The rescue binding is `Exception`, so Crystal's static
type is `Exception+`, which has no `<=>` overload even though the runtime value
`NilErr` defines one (answering nil).

## Experiment

Emitted/build: `undefined method '<=>' for Exception+`. Hand-patching the call
to a per-class `case` — `when NilErr then __spc.<=>(e)`, `else
__spc.same?(e) ? 0 : nil` — built and answered CRuby exactly (nil). The
`else` arm is Ruby's Object#<=> for any other exception instance.

## Change

`cr_emit_call_special` gains an Exception-receiver `<=>` arm: when some
program exception class walks to a `<=>` definition, the call emits a
single-evaluation `case` over those classes (calling the program method) and
the Object#<=> identity rule otherwise. A receiver with no user definition
keeps its previous path.

## Measurement

Manifest delta is exactly one program: the target BUILDFAIL->**PASS**,
byte-identical to CRuby. No PASS regression, no new DIFF.
`bash scripts/crystal_agent_gate.sh`: green (inventory 32 rows; ledger
agree=108 refuse=19 diverge=2).

## Conclusion

One BUILDFAIL->PASS. HEAD: PASS **1,724** / DIFF 32 / BUILDFAIL **207** /
REFUSED 7,194.
