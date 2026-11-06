# A compound arithmetic assignment on a nilable Integer ivar answers Ruby's nil semantics

(iteration 777, 2026-11-06)

## Item

`test_nil_free_method_version` (`undefined method '-' for Nil (Int64 | Nil)`):
`@timer -= @rate` in a class whose ivars are nil until `reset`.

## Measurement

The emitter declares a nilable ivar `@timer : Int64?` but emitted the compound
form `@timer -= @rate` unchanged, which Crystal rejects on the nilable left
side. The other operations in the method already insert `.not_nil!`, and at
runtime only the FIRST one (`@timer -= @rate`, before `reset`) meets nil, where
CRuby answers `NoMethodError: undefined method '-' for nil` (class and message
are both printed). `.not_nil!` would raise NilAssertionError with a different
message, so the nil case needs Ruby's own raise.

## Change

The `InstanceVariableOperatorWriteNode` arm expands a compound
`+ - * / % &` on a NILABLE `TY_INT` ivar to
`@x = sp_nilint_op(@x, val, "op")`. The helper raises
`NoMethodError: undefined method 'op' for nil` for a nil receiver
(`nil & 7` is the coerced `TypeError: nil can't be coerced into Integer`
instead), `TypeError: nil can't be coerced into Integer` for a nil operand, and
otherwise answers the Integer arithmetic with floor division for `/`.

## Result

Manifest delta exactly ONE program: `test_nil_free_method_version`
BUILDFAIL->**PASS**, byte-identical to CRuby (the pre-reset NoMethodError class
and message, the seven arithmetic answers, and the post-clear step). No PASS
regression, no new DIFF. Gate green (`JOBS=12`; manifest PASS, inventory PASS at
32 rows, ledger agree=108 refuse=19 diverge=2). Counts at HEAD expected: **PASS
1,686 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 231 / REFUSED 7,208**.
