# 2026-11-02 — the `String | SpStr` parameter prune reaches scalar kinds (5 BUILDFAIL→REFUSED)

Iteration 491. Debt item 2 from iteration 487's `String#dup` rung: the
`(SpStr | String | Nil)` parameter receiving an Integer
(`test/share_strings_boxed_puts`).

## The gap

`cr_scan_spstr_params` marks a parameter `String | SpStr` when a call site hands
it a mutable String (the shared identity must survive), and
`cr_spstr_param_prune` unmarks it — refusing the call site by name — when
another call site hands a **user object**, because the emitted
`String | SpStr` signature cannot take one. The comment on that prune already
named "an Integer" as a case, but the code only tested `ty_is_object`, so a
SCALAR kind (Integer, Float, Symbol, Bool, a container, a Time, ...) slipped
through and became a Crystal build error at the call site.

## The measured trap

Extending the prune to every definite non-String kind (nil and poly/unknown
still pass) turned `test_primitive_eq_user_class` — a baselined PASS — into a
REFUSED program. Its `Sp_Box#==(other : (String | SpStr)?)` is reached from
`b == ms` (a mutable String, which is what marks the parameter) and from
`b == 5`, `b == :foo`, ... and yet the emitted program compiles: **Crystal's
`Object#==` is a generic fallback**, so a class that NARROWS its `==` parameter
still answers a non-matching operand with `Object#==` (false) — exactly the
behaviour the test's own comment describes. A `==`/`!=` call site therefore
never needs the signature to accept the value, so the prune skips those two
names. Re-measured: the PASS holds.

## Change

`cr_spstr_param_prune` unmarks (and refuses at the call site, by name) when the
argument is any DEFINITE kind other than String/StrBuf/nil/void plus the
poly/unknown families, and skips `==`/`!=` call sites for the Object#== fallback
reason above. The refusal text is generalized (a parameter receiving a mutable
String at one site and a definite non-String at another), since the marking can
come from either the body's mutation or a call site.

## Result

Manifest delta is exactly five programs, all `BUILDFAIL` at the baseline, all
now REFUSED with the named reason (no PASS lost, no new DIFF):
`test_share_strings_boxed_puts`, `test_yield_inplace_face_receiver`,
`test_split_poly_recv_regexp`, `test_share_strings_boxed_hash_key`,
`test_index_op_write_user_class`. The six-program subset reports 1 PASS
(`test_primitive_eq_user_class`, held) and 5 REFUSED.

Gate green (`JOBS=12`: build, refusal gate, emission manifest regenerated with
exactly those five rows, DIFF inventory unchanged, ledger agree=107 refuse=19
diverge=2).

Expected at HEAD: **PASS 1,436**, DIFF **90**, BUILDFAIL **315**, REFUSED
**7,316**.

## Follow-up

`test_share_strings_boxed_puts` is now an honest refusal but a possible PASS: it
needs (a) the parameter's emitted union widened with the definite foreign kinds
when every body use of the parameter is a RENDERING use (`puts value`), (b)
`puts` of a value that may be an SpStr routed through a `SpStr`-first overload
(the existing arm needs a definite SpStr), (c) `puts` of a method returning an
SpStr (`copy_text`), which today adds a spurious newline, and (d) the `sp_puts`
Array flattener routing an SpStr ELEMENT through `to_s`. Measured on a
hand-patched .cr: all four are needed before the program matches CRuby; (c) and
(d) are latent divergences no baselined PASS exercises. Left for a rung of its
own.
