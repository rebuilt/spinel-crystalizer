# `prepend` on a receiver that may be a mutable String

(iteration 792, 2026-11-06)

## Item

`test_string_boxed_local_container_element` (`undefined method 'prepend' for
Int64`): `s = [+"xy", 1][k]; a = [s, 2]; a[0].prepend("^")`.

## Measurement

`a[0]` is emitted `sp_mut_index(a, 0)` of type `Int64 | SpStr`; Ruby's mutable
String prepends in place (the alias sees `"^xy"`), while the runtime union has
no single `prepend`. The existing maybe-SpStr mutator dispatch block already
routes `<<`, `concat`, `upcase!` and `insert`; `prepend` was missing.

## Change

`prepend` (one argument, no block) on a receiver the mutator block classifies as
maybe-SpStr emits `sp_mut_prepend(recv, arg)`: the SpStr overload prepends in
place (the argument through the String-append conversion), and every other kind
raises Ruby's `NoMethodError: undefined method 'prepend' for an instance of X`.
The NoMethodError class flag is set where the arm fires (the class is emitted
earlier than the helper section).

## Result

Manifest delta 7 programs, all re-run: `test_string_boxed_local_container_element`
BUILDFAIL->**PASS**, byte-identical to CRuby (`"^xy"`, `["^xy", 2]`); one
recorded REFUSED→BUILDFAIL exposure (`test_string_prepend_boxed_arg`); the rest
held. No PASS regression, no new DIFF. Gate green (`JOBS=12`; manifest PASS,
inventory PASS at 32 rows, ledger agree=108 refuse=19 diverge=2). Counts at HEAD
expected: **PASS 1,706 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 222 / REFUSED 7,197**.

## Also measured (not landed)

A `raise` whose class is a computed class VALUE was translated to a per-class
if-chain (native exceptions + the program's exception classes, else TypeError);
it changed only `test_raise_class_value_user_method`, which then failed at
`e.label` on the `Exception`-typed rescue binding — the exception-receiver
union dispatch is the missing model — so the translation was reverted.
