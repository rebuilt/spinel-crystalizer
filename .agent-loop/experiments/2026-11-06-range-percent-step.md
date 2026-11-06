# Range#% is Range#step, with Ruby's coercion errors

(iteration 766, 2026-11-06)

## Item

The BUILDFAIL singleton `test_boxed_range_percent`
(`undefined method '%' for Range(Int64, Int64)`): a Range read from a mixed
array, then `%`.

## Measurement

CRuby's answers for the whole program were captured first:

```
(1..10) % 3    => [1, 4, 7, 10]
(1..10) % 2.5  => [1.0, 3.5, 6.0, 8.5]
(1...10) % 3   => [1, 4, 7]
(1.0..2.0) % 0.5 => [1.0, 1.5, 2.0]
(1.0...2.0) % 0.5 => [1.0, 1.5]
(x % 3).map    => [2, 8, 14, 20]
x % 0          => ArgumentError: step can't be 0
x % -1         => []
7 % 3          => 1 ;  7.5 % 2 => 1.5
x % "a"        => TypeError: String can't be coerced into Integer
x % nil        => TypeError: nil can't be coerced into Integer
```

Crystal's `Range#step(n)` answers the same VALUES (including `[]` for a
negative step), but a zero step raises `"Zero step size"` and a String/nil step
fails to COMPILE. So the arm is a helper over `Range#step` with CRuby's two
messages.

The receiver reaches the emitter as a union in two shapes whose CRYSTAL value
is already a Range: `x = [(1..10), 5][0]` (the write is folded to the selected
Range; the read may sit in a block, so the single write is related by subtree
containment, not scope identity) and the inline `[(1...10), 5][0] % 3` (the
read is folded at emission). Both needed recognition; the analyzer type is
TY_POLY in each.

## Change

A `%` with one argument whose (peeled) receiver is a `TY_RANGE`/`TY_FLOAT_RANGE`
local whose single write is the folded range read (`cr_local_folded_range`) or
the inline fresh-array read selecting a Range (`cr_fresh_read_range`) is emitted
as `sp_range_pct(recv, arg)`. The helper raises Ruby's TypeError texts for
String/nil and `step can't be 0` for zero, then answers `Range#step(n).to_a`
(the Array form covers the program's `.to_a` and `.map` uses).

## Result

Manifest delta exactly ONE program: `test_boxed_range_percent`
BUILDFAIL->**PASS**, byte-identical to CRuby (all twelve lines, including the
error classes and messages). No PASS regression, no new DIFF. Gate green
(`JOBS=12`; manifest PASS, inventory PASS at 32 rows, ledger agree=108
refuse=19 diverge=2). Counts at HEAD expected: **PASS 1,680 / DIFF 32 /
EXITDIFF 2 / BUILDFAIL 238 / REFUSED 7,208**.
