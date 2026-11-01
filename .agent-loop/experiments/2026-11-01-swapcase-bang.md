# 2026-11-01 — String#swapcase! on a shared mutable handle (1 PASS)

## Item

`test_bang_result_through_shared_handle`: `u = h3[:a]` is an `SpStr`, and
`u.swapcase!` failed (`undefined method 'swapcase!' for SpStr`). SpStr carries
every Ruby in-place mutator the emitter routes to it (upcase!, downcase!,
capitalize!, strip!, chomp!, reverse!, succ!, sub!, gsub!, insert, ...) but not
swapcase!.

## Change

A `swapcase!` arm for a definite SpStr emits the gated
`sp_str_swapcase_bang(s : SpStr)`: it builds the Ruby-exact case flip through
the same char predicate `sp_str_swapcase` uses, answers nil when the text did
not change, and otherwise replaces the buffer on the receiver (keeping its
identity, which the shared-hash handle observes). A user-defined `swapcase!` is
left to its own method.

## Result

Manifest delta is exactly 1 program: `test_bang_result_through_shared_handle`
BUILDFAIL→**PASS**, byte-identical to CRuby on all sixteen lines (the shared
handle sees the flips and the nil-on-no-change answers). No other emission moved,
so no baselined PASS could regress; no new DIFF. Agent gate green; ledger
agree=107 refuse=19 diverge=2.

The abandoned union-`<<` experiment is recorded separately in
`experiments/2026-11-01-union-shovel.md` (Crystal unifies the generic's element
with the argument, so the union must be split at the call site).

## Conclusion

Land it. Expected at HEAD: **PASS 1,372**, BUILDFAIL 333, REFUSED 7,347.
