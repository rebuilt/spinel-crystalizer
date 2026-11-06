# A selected ARRAY literal read is cast when it is a call's receiver

(iteration 773, 2026-11-06)

## Item

`test_boxed_range_user_iterator` (`undefined method 'map' for String
(compile-time type is (Array(Int64) | String))`):
`[[5, 6], "x"][0].map { |v| v + 1 }`.

## Measurement

The inline mixed-literal read casts a selected scalar/object/hash element
(iterations 755/758/761), but a selected ARRAY literal was deliberately left
uncast: the first attempt cast a LOCAL's selected array too, which built
`test_combination_each_spread_value` (BUILDFAIL) and exposed its
`combination`/`permutation` self-return DIFF. The distinguishing shape is the
read's USE: the failing element is read inline and immediately called
(`[...][0].map`), while the combination program binds `b = [[…],1][0]` to a local.
The first cut of this change keyed on the wrong node (the array literal's parent
is always the index call), which still cast the local write; keying on the
READ's parent fixed it.

## Change

In `cr_fresh_literal_elem_ty`, a selected ArrayNode is cast when the index READ
is directly a CallNode's receiver (its parent is that CallNode) and that call is
not `combination`/`permutation`/`repeated_combination`/`repeated_permutation`.
A read bound to a local (or used any other way) keeps the previous uncast union.

## Result

Manifest delta exactly ONE program: `test_boxed_range_user_iterator`
BUILDFAIL->**PASS**, byte-identical to CRuby (the user `Bag#each/#map`, Range
`each/map/select`, endless range, and the mixed-array `map`). No PASS regression,
no new DIFF (`test_combination_each_spread_value` is untouched). Gate green
(`JOBS=12`; manifest PASS, inventory PASS at 32 rows, ledger agree=108 refuse=19
diverge=2). Counts at HEAD expected: **PASS 1,683 / DIFF 32 / EXITDIFF 2 /
BUILDFAIL 234 / REFUSED 7,208**.
