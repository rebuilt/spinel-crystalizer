# A zero-argument `prepend` on a poly receiver answers the receiver

Date: 2026-11-01 (iteration 458). Frontier rebuilt from
`scripts/crystal_buildfail_survey.sh` on run `20261101-141218` (the largest
clusters are the parked poly-hash stores; the tail is singletons).

## Question

`test_yield_receiver_builtin_star_plusat_prepend_slice_bang` is one of the
tail singletons (`wrong number of arguments for 'SpStr#prepend'`). It calls
`yield.prepend` with no arguments and block sites that answer a mutable String
and two Arrays.

CRuby: `x.prepend` with no arguments answers the receiver itself for a String
(`"abc".prepend` is `"abc"`) and for an Array, and raises NoMethodError for a
kind without the method. The emitted code was the raw Crystal call
`yield.prepend()`, and `SpStr#prepend` requires one argument.

## Implementation

- `sp_prepend_none(x)` (gated on `uses_prepend_none`): String/SpStr/Array arms
  answer the argument; the generic arm raises Ruby's NoMethodError with the
  receiver's class name.
- `cr_emit_call_special`: a zero-argument `prepend` on a POLY/UNKNOWN receiver
  routes through it (a definite String/Array receiver keeps its own path).

## Result

Manifest delta is exactly 1 program, and it stays **BUILDFAIL**: the next seam
is `yield.slice!(1, 2)` — `Error: undefined method 'slice!' for SpStr` (SpStr
has no `slice!` at all; Ruby's String#slice!(start, len) removes and answers the
removed substring, nil when the start is out of range, and the same call must
work on the two Array sites). That is a helper plus a poly dispatch, i.e. the
next item in this family; this rung removes one of the two blockers.

No PASS change, no PASS regression, no new DIFF. Gate green (manifest 9,159
programs, inventory, ledger agree=107 refuse=19 diverge=2).

Expected at HEAD: PASS 1,397, DIFF 93 (3 fixable), BUILDFAIL 320, REFUSED 7,347.
Next item: `slice!(start, len)` for a mutable String and an Array behind a poly
receiver (the remaining blocker of this program), then the survey tail.
