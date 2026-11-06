# `<<` through a hash/array element that may be a mutable String or nil

(iteration 780, 2026-11-06)

## Item

`test_string_param_or_arm_handle` (`undefined method '<<' for Nil (SpStr | Nil)`):
`h = { k: (s || nil) }; h[:k] << "!"` where `s` is a `String | SpStr` parameter.

## Measurement

The hash value is `s || nil`, so the element read's Crystal type is
`SpStr | Nil` and `<<` has no single receiver. Ruby dispatches on the runtime
value: the mutable String appends in place (the handle is shared, so `s` and
`h[:k]` both change), and nil raises
`NoMethodError: undefined method '<<' for nil`. A first attempt widened the
GENERAL `cr_value_may_spstr` (parens/statements/`||`/SpStr parameters); that
changed 54 programs and regressed 5 PASSes (e.g. `test_issue_3227_container`,
where `[a, "z", 1]` makes `1 << x` a bit SHIFT) plus two DIFFs, so it was
narrowed to this arm only.

## Change

A dedicated `cr_shovel_recv_may_spstr` recognises the exact receiver shape — an
index read of a local whose only write is a hash/array literal whose values are
all stringish/Nil in the emitted union (a non-string scalar element declines the
arm, keeping `<<` a shift) and at least one value may be a mutable String
(through parens/statements and `||`/`&&`, with a `String | SpStr` parameter arm).
The `<<` is emitted as a single-evaluation `case`: `when Nil` raises Ruby's
NoMethodError, else `sp_str_shovel(value, arg)`; the general handle decisions are
untouched.

## Result

Manifest delta 2 programs, both re-run: `test_string_param_or_arm_handle`
BUILDFAIL->**PASS**, byte-identical to CRuby (the shared handle, `equal?`, and
the mutated hash/parameter); `test_string_returned_arg_stored_unaffected` held
PASS. No PASS regression, no new DIFF. Gate green (`JOBS=12`; manifest PASS,
inventory PASS at 32 rows, ledger agree=108 refuse=19 diverge=2). Counts at HEAD
expected: **PASS 1,688 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 229 / REFUSED 7,208**.
