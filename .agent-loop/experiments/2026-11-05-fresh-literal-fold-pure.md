# Folding a fresh array literal read at a constant index (iteration 755,
2026-11-05)

## Item

The union-receiver family (`test_poly_walk_array_kinds`,
`test_boxed_range_iterators`): the receiver's emitted Crystal type is the
array literal's union because `[x, 1][0]` / `[2..5, 1][0]` is typed as
`Array(Array(Int64) | Int64)`, so `v.each` / `r.map` do not compile.

## Measurement

The existing fold arm only fires when every element is a literal AND the
selected one is a ConstantRead (the class-value case). Extending it to drop
side-effect-free discarded elements and emit the selected element gives the
expression its own type (`[2..5, 1][0]` becomes a Range).

Measured first WITHOUT a selected-kind restriction: 59 changed programs, 3
BUILDFAIL→PASS and **3 new DIFFs** (`test_boxed_count_value`,
`test_combination_each_spread_value`, `test_poly_index_boxed_range`) — the fold
hands a concrete Hash/String/Array type to downstream arms that own Ruby
semantics only on the union spelling (`Hash#count(pair)`, `String#[]` Char, a
concrete array's `each` self-return). Restricting the SELECTED element to a
Range literal, a read, or a constant removed those three; dropping `ArrayNode`
from the allowed selected kinds removed
`test_combination_each_spread_value`'s concrete-array self-return regression.

## Change

In the fresh-literal constant-index fold: every DISCARDED element must be
`cr_fresh_pure` (literals, reads, constants, ranges/arrays of those — no calls
or assignments), and the SELECTED element (after peeling parentheses) must be a
Range literal, a local/ivar read, or a constant. The selected element is
emitted as-is, so its own side effects remain in Ruby's order.

## Result

Manifest delta 22 programs, all re-ran with **2 gains** and no PASS regression,
no new DIFF:

- `test_boxed_range_iterators` BUILDFAIL→**PASS**
- `test_poly_walk_array_kinds` BUILDFAIL→**PASS**

Gate green (manifest PASS, inventory PASS at 32 rows, ledger agree=108
refuse=19 diverge=2). Counts at HEAD expected: **PASS 1,664 / DIFF 32 /
EXITDIFF 2 / BUILDFAIL 258 / REFUSED 7,204** (the DIFF count includes
iteration 750's `test_case_when_matcher_any_subject`, row owed at adoption).
