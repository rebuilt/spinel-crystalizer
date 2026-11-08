# Exception#exception: identity / copy-with-message (1 BUILDFAIL->PASS)

## Hypothesis

`test_exception_exception_self` calls `e.exception(e)`, `e.exception(other)`
and `e.exception("z")`; Crystal's Exception has no `exception`. Ruby's rule:
no argument answers the receiver; an exception argument answers the receiver
itself when it is the same object, else a copy of the RECEIVER's class carrying
the argument's message; a String argument is the message.

## Experiment

Emitted and built the program: `undefined method 'exception' for RuntimeError`.
Probes against CRuby confirmed the identity and copy rules. Hand-patching the
emitted calls to the receiver, `e.class.new("b")` and `e.class.new("z")` built
and answered byte-identically (class name, message, identity all agree).

## Change

`cr_emit_call_special` gains an `exception` arm for a `TY_EXCEPTION` receiver:
no argument emits the receiver; a `TY_EXCEPTION` argument emits a
single-evaluation begin-expression that answers the receiver when the argument
is the same object (`same?`) and otherwise
`<recv>.class.new(<arg>.message)`; a String/mutable-String argument emits
`<recv>.class.new(<arg>)`. A program-defined method of the name keeps the
ordinary path.

## Measurement

Manifest delta exactly one program: the target BUILDFAIL->**PASS**,
byte-identical to CRuby (all five lines, including the `.class` name and the
unchanged `e.message`). No PASS regression, no new DIFF.
`bash scripts/crystal_agent_gate.sh`: green (inventory 32 rows; ledger
agree=108 refuse=19 diverge=2).

## Conclusion

One BUILDFAIL->PASS. HEAD: PASS **1,717** / BUILDFAIL **214** / REFUSED 7,194.
