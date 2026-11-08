# `equal?` on a POLY receiver through sp_ident (1 BUILDFAIL->PASS)

## Hypothesis

`test_array_delete_user_eq_return` calls `removed.equal?(last)` where `removed`
is the union answer of `a.delete(:hit)` (`Needle | Symbol | Nil`). Crystal has
no `equal?`, and the emitter's sp_ident identity arm excluded POLY/unknown
receivers, so the raw call failed to compile. `sp_ident` already dispatches on
the runtime class and unboxes one boxed side, which is exactly Ruby's object
identity for any value.

## Experiment

Emitted/build: `undefined method 'equal?' for Needle` at
`removed.equal?(last)`. Allowing the arm for a poly/unknown receiver and
emitting `sp_ident(removed, last)` built and answered byte-identically to CRuby
(identity of the removed Needle, the array contents, the nil answers and the
fallback block).

A second program was exposed by the broad arm: `test_box_random_argf` then
builds and DIVERGEs on `Random::PCG32` vs `Random` and `IO::ARGF` rendering —
a separate class-name/inspect rung. The arm therefore excludes a
mixed-literal element receiver (`cr_mixed_literal_elem`), which keeps that
program at its BUILDFAIL instead of landing an unclassified DIFF.

## Change

The `equal?` identity arm now accepts a POLY/unknown receiver (keeping the
boxed-receiver arm below it, the two-string-literal exclusion and the
user-method gate) but not a mixed-literal element.

## Measurement

Manifest delta is exactly three programs, all re-run:
`test_array_delete_user_eq_return` BUILDFAIL->**PASS**;
`test_string_alias_out_of_container` holds PASS;
`test_attr_assign_value_overridden_writer` holds BUILDFAIL. No PASS
regressions, no new DIFF. `bash scripts/crystal_agent_gate.sh`: green
(inventory 32 rows; ledger agree=108 refuse=19 diverge=2).

## Conclusion

One BUILDFAIL->PASS. HEAD: PASS **1,721** / DIFF 32 / BUILDFAIL **211** /
REFUSED 7,193.
