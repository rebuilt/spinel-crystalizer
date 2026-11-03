# 2026-11-02 — `Array#insert(index, obj)` helper: built, measured, REVERTED

Iteration 524. Frontier: the four `Array#insert`-sole-obstacle programs, which
iteration 508 named as blocked on Ruby's nil padding.

## What was built

A gated `sp_arr_insert(a, i, v)` spelling Ruby's rule — a negative index counts
from the end + 1, the value is inserted BEFORE the index, `i == size` appends, and
the receiver is the answer — plus an arm for a two-argument `insert` on an Array
receiver (the multi-value form stays refused).

## Why it was reverted

The helper is correct, but it buys nothing measurable and costs two exposures: over
the four programs that mention `insert`, NONE reaches it as its last blocker.
`test_int_array_full_queue` stops on `Array(Int32)#<<` receiving an Int64
(`q << (r * 3)`) and `test_shared_string_into_typed_array` on `Array(String)#<<`
receiving an SpStr; the other two use String#insert on an immutable String (the
mutability rung). Status: 0 PASS gained, 2 REFUSED→BUILDFAIL exposures.

A useful note for a later attempt: the helper's past-the-end case raises where Ruby
PADS with nils, so it must land together with the nil-extension rung (or be gated
to a statically in-range index, as the iteration-513 append slice is).

## Result

Reverted; tree at HEAD; manifest check green (1873 emitted / 7286 refused). Counts
stand: **PASS 1,468**, DIFF **86**, EXITDIFF 2, BUILDFAIL **317**, REFUSED **7,286**.
