# 2026-11-02 — `map`/`each` on a union receiver (`sp_*_any`): measured and REVERTED

Iteration 511. Frontier item (2): the five exposures iteration 510 created. The
`map`/`each`-on-a-union one was attempted first (`undefined method 'map' for
Int64` in `test_boxed_range_iterators`, `test_issue_2924`,
`test_poly_walk_array_kinds`).

## What was built

A gated helper pair dispatching a `map`/`each` block call on the run-time kind —
`sp_map_any`/`sp_each_any` with `Array(T)` (and `Range`, `Hash`) arms plus a
raising catch-all (Ruby's NoMethodError). The arm fired for a receiver whose
analyzer type is POLY/UNKNOWN or whose emitted type is a union.

## Why it was reverted (two measured reasons)

1. **The gate is far too wide.** 29 programs changed emission; over that subset
   the run gave 19 BUILDFAIL, 2 DIFF and 8 PASS — including a PASS REGRESSION
   (`test_poly_each_mutating_block`, baselined PASS, became BUILDFAIL). Only
   `test_issue_2924` gained.
2. **Crystal cannot express the catch-all's block arity.** `def f(v, &block)`
   declares a ZERO-argument block, so a call site passing `{ |x| ... }` fails
   with `wrong number of block parameters (given 1, expected 0)`. The generic
   spellings `&block : *T -> U` and `&block : Proc(*T, R)` are parse/scope errors
   (a `forall` variable cannot be introduced by a block restriction), so a
   catch-all that ignores its block cannot be written. The two failing programs
   (`test_poly_walk_array_kinds`, `test_boxed_range_iterators`) both hit it.

A correct shape needs either a per-kind call-site dispatch (a `case` over the
union with the block call inside each arm) or a positional `Proc` argument
instead of a block — both are bigger than a rung.

## Result

Reverted; tree at HEAD, manifest check green (1873 emitted / 7286 refused). The
five iteration-510 exposures are sized for the next items: `exception_message_nul`
(`e.message` is `String?` in Crystal — the parked nilable-message rung),
`exception_subclass_result_slot` (`StopIteration#result`), `rescue_arms_share_a_name`
and `rescue_module_bare_reader` (a rescue arm's static class), and
`string_handle_initialize_arms` (a class-value `.new` dispatch arm passing an SpStr
to a `String` parameter).

Counts unchanged: **PASS 1,464**, DIFF **88** (2 rows owed), BUILDFAIL **320**,
REFUSED **7,285**.
