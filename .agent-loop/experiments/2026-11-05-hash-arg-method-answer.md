# A widening hash argument reached through a method's answer (1 BUILDFAIL→PASS)

Date: 2026-11-05 (iteration 713).

## Frontier item

The BUILDFAIL survey's largest cluster (`expected argument #1 to 'Hash(…)#[]=' to
be Symbol, not String`, 3 programs): a hash passed to a parameter the method
stores other key/value kinds into must be widened where it is built.
`test_hash_arg_through_sequence` was the example.

## Measurement

The scan `cr_scan_hash_arg_boxing` already follows a parenthesised SEQUENCE
(`cr_seq_value`) and boxes a literal argument — measured: `st({a: 1})` and
`st((1; {a: 1}))` both emitted `{ sp_box(:a) => sp_box(1_i64) }`. The failing
argument was `st((lg(:b); mkhash))`, where the value is a METHOD's answer
(`def mkhash = {a: 1}`): `cr_mark_hash_box` only handles a HashNode or a local,
so a CallNode argument was ignored and the callee's stores hit the concrete
`Hash(Symbol, Int64)`.

## Implemented

In `cr_scan_hash_arg_boxing`, after unwrapping the argument, a zero-argument
bare call whose callee's body TAIL is a hash literal has that literal marked with
`cr_mark_hash_box` (the answer and the argument are the same object, so the
callee's widening stores must see the boxed spelling). Nothing else about the
call is rewritten.

## Result

`test_hash_arg_through_sequence` BUILDFAIL→**PASS**, byte-identical to CRuby
(all four lines, including the `$log` sequence order). Manifest delta: exactly
ONE program. Targeted 3-program run: the target PASS, the two sibling
`Hash#[]=` BUILDFAIL programs unchanged, no regressions, no new DIFF.

Gate: the full `crystal_agent_gate.sh` at `JOBS=12`.
