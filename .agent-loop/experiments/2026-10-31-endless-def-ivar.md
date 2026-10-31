# An endless-def `initialize` and the nilable ivar (iteration 349)

## Hypothesis

`test_hash_reader_as_key` failed inside Crystal's own `Hash#hash`
(`key.hash.to_u32!`, "undefined method 'to_u32!' for Nil"): a class with
`attr_reader :hash` and `def initialize(h) = @hash = h` declared `@hash : Int64?`,
so the reader answered a nilable type.

`cr_ivar_assigned_in_init` scanned only the `StatementsNode` array of the
initializer body, and an ENDLESS definition (`def initialize(h) = @hash = h`)
has the write as the body itself, so the scan said "not assigned" and the
declaration went nilable. The fix reads the single write node too.

## Measurement

Applied and measured over the whole manifest: **zero programs changed**. Class
`R` in that program was already declared `@hash : Int64` (its write reaches the
concrete type through another path), and class `N`'s nilable slot is CORRECT —
the program passes literal nil (`N.new(nil)`), so
`cr_ivar_gets_nilable_param` marks it nilable on purpose. The remaining build
error is Ruby's own contract: `N#hash` answering nil makes CRuby raise TypeError
when the object is used as a Hash key, while Crystal rejects it at COMPILE time
inside its stdlib — the nilable-`hash` rung, not an ivar-declaration bug.

Reverted (no metric movement, no behaviour change).

## Result

No source change. Counts hold: PASS 1,243 expected, DIFF 66, BUILDFAIL 316,
REFUSED 6,312.
