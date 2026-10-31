# A literal nil in `initialize` makes the ivar nilable (iteration 332)

## Hypothesis

`def initialize = @v = nil` on an ivar the inference typed `String` declares
`@v : String` and the class does not build (`instance variable '@v' of Sp_Box
must be String, not Nil`). `cr_ivar_gets_nilable_param` already widened the
declaration when `initialize` assigns straight from a parameter a call site
passes literal nil to; a literal `nil` value is the same fact.

## Change

`cr_ivar_gets_nilable_param` also answers 1 for a top-level `initialize` write
whose value is an `NK_NilNode`.

## The nilable reads behind it

The two programs that the widening exposed also needed the CLASS and IDENTITY
tests to read a nilable slot without asserting: Ruby's nil answers `false` to
`is_a?`/`kind_of?`/`instance_of?` and `Klass === nil`, and NilClass defines
`equal?`/`eql?`, so `@h.is_a?(Hash)` on an ivar still nil must not raise
`NilAssertionError`. `cr_emit_recv_nilok` sets the generator's `nil_ok` around
the receiver read in the `is_a?`/`kind_of?`/`instance_of?` arm and in the
`eql?`/`equal?` arms (`sp_eql`/`sp_ident` handle a nil operand), and the `===`
arm added at iteration 331 emits its operand nil-tolerantly (`String === h[:b]`
on a missing key is `false`, not `KeyError`).

## Result

Manifest delta is 17 programs (2 baselined PASS, 1 baselined DIFF, 14
BUILDFAIL). A targeted run over exactly those keeps the 2 PASSes and the DIFF
and converts NINE BUILDFAILs to PASS:

`test_boxed_writer_arm_nilable_int_param`, `test_class_eqq_nullable_string`,
`test_inline_rbs_signatures`, `test_int_min_nullable_slot_holds`,
`test_local_empty_array_push_promotion_propagates`, `test_logical_pointer_guard`,
`test_nilable_container_class_tests`, `test_nil_ivar`,
`test_poly_reader_nilable_int`.

No new DIFF, no inventory change. Expected at HEAD: **PASS 1,236**, DIFF 66,
BUILDFAIL 328, REFUSED 6,307.
