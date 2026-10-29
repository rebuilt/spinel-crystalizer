# 2026-10-29 — `Array#delete_at` answers nil past the end; `insert(i)` with no values is a no-op (+1 PASS)

## Probes

- The corpus's two `delete_at` programs fail because Crystal's `delete_at`
  raises `IndexError` for an out-of-range index where Ruby answers nil (a
  negative index counts from the end in both). Crystal has **no** `delete_at?`
  (probed), so the nil form is a gated helper:
  `sp_arr_delete_at(a, i)` → `nil` when `i` is past either end, else
  `a.delete_at(j)`.
- Ruby's `Array#insert(i)` with **no values** answers the receiver unchanged and
  does not even validate the index (probed: `[1,2].insert(-9)` → `[1,2]`), while
  Crystal's `insert` requires a value. The arm emits the receiver.

## Measured

All 118 corpus programs mentioning `.insert(`/`.delete_at(`:

| old → new | programs |
|---|---|
| REFUSED → PASS | 1 (`test_class_name_collision_across_modules`) |
| REFUSED → BUILDFAIL | 1 (`test_issue_3298`) |
| anything → worse | 0 |

`test_issue_3298` advances past `delete_at` and stops on an unrelated SpStr gap:
`@cookies = [+""]` against a declared `Array(String)` (the SpStr-in-array value
model), so it is a legitimately-advanced build error rather than a
`delete_at` problem. `test_array_insert_no_values` still refuses: it also uses
the *padding* form (`insert(1, 9)`, which needs nil elements).

Manifest: one NEW-EMIT + two CHANGED (both programs whose `insert`/`delete_at`
emission changed and whose status is unchanged).

Expected adopted-relative: **PASS 1,099**, DIFF 69, BUILDFAIL 349, REFUSED
6,420.
