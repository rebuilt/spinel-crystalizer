# Hash per-name arity table for the splatted-builtin raises (measured, REVERTED)

Date: 2026-11-05 (iteration 694) — no source change.

## Implemented

The correction recorded by iteration 693: instead of a blanket "count other than
one" rule, each Hash name's own Ruby arity decides —

| name | arity |
|---|---|
| `[]`, `key?`, `has_key?`, `include?`, `member?`, `delete`, `key`, `value?`, `has_value?` | exactly 1 |
| `fetch` | 1..2 |

A call outside its range emits Ruby's
`ArgumentError: wrong number of arguments (given N, expected X)` (X spelled `1`
or `1..2`), instead of letting Crystal reject the splat-expanded call at compile
time.

## Measured

Manifest delta: exactly ONE program (`test_splat_builtin_predicate_family`), and
the eleven PASS→DIFF regressions of iteration 693 are GONE (the arity table fixed
them, as predicted). But the target still does not pass: it moves REFUSED→
BUILDFAIL and stops at its next seam
(`expected argument #3 to 'sp_ruby_split' to be (Int64 | Nil), not String` — a
Splatted String `limit`, which Ruby answers with a TypeError). No gain, one
exposure ⇒ reverted.

## Conclusion

The arity table is correct and regression-free but buys nothing alone: the
program's next seam is the splat-expanded `split` limit, whose Ruby answer is a
TypeError ("no implicit conversion of String into Integer"). The next attempt
should add that type check to the splat expansion *and* the arity table together,
so one program can move to PASS instead of to a new exposure.

## State

Tree at HEAD (`74230fcad`), gate green (manifest PASS, inventory PASS at 32
rows). Counts unchanged: **PASS 1,592 expected / DIFF 32 / BUILDFAIL 274
expected / REFUSED 7,259**.
