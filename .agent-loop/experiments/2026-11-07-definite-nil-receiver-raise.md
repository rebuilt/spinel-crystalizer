# An ordinary method call on a definite nil receiver raises Ruby's NoMethodError (2 BUILDFAIL->PASS)

Iteration 796 had tried a broad nil-receiver translation and reverted it (it
regressed `!nil`, `nil&.foo` and exposed the Rational gap). This iteration
lands the NARROW form with the operator/safe-navigation/NilClass-surface gates
that measurement demands.

## Experiment

`test_issue_2949` writes `arr = [nil]; u = arr.first; label = (flag ? u.details
: "~")` and builds both ternary arms, so Crystal has to compile `u.details`
even though the runtime flag is false. Emitted/build: `undefined method
'details' for Nil`. Hand-patching the call to
`raise NoMethodError.new("undefined method 'details' for nil")` answered CRuby
byte-for-byte. `test_return_nil_call_scalar_return` is the same shape.

A first cut regressed the baselined PASS `test_nil_match_op_variable`:
`NilClass#=~`/`!~` are legal (`nil =~ re` is nil, `nil !~ re` is true), and
`=~`/`!~` are not in `cr_is_binop`. They are excluded now.

## Change

`cr_emit_call_special` ends with: a plain method call (no block) on a receiver
that is a definite nil — `comp_ntype == TY_NIL`, or `cr_expr_definite_nil`
(nil literal, a local whose only write is one, or a constant-index read of an
all-nil literal array) — emits Ruby's
`raise NoMethodError.new("undefined method '<name>' for nil")`. The arm excludes
operators (`cr_is_binop`, `!`, `-@`, `+@`, `=~`, `!~`), safe navigation, the
NilClass surface (`nil?`, `to_s`, `inspect`, `to_a`, `to_h`, `to_i`, `to_f`,
`to_r`, `to_c`, `rationalize`, `hash`, `class`, `dup`, `clone`, `freeze`,
`frozen?`, `equal?`, `eql?`, `display`, `object_id`, `itself`, `then`, `tap`,
`is_a?`, `kind_of?`, `instance_of?`) and a program method of the name.

## Measurement

Manifest delta is 5 programs, all re-run through the corpus harness:
`test_issue_2949` and `test_return_nil_call_scalar_return` BUILDFAIL->**PASS**;
`test_call_plan_target_view` holds DIFF, `test_nilclass_bool_ops_conversions`
and `test_super_initialize_tail_rescue_mod` hold BUILDFAIL. The `=~`/`!~`
regression was caught in the targeted subset and fixed before the gate. No PASS
regression, no new DIFF. `bash scripts/crystal_agent_gate.sh`: green (inventory
32 rows; ledger agree=108 refuse=19 diverge=2).

## Conclusion

Two BUILDFAIL->PASS. HEAD: PASS **1,723** / DIFF 32 / BUILDFAIL **208** /
REFUSED 7,194.
