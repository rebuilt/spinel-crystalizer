# 2026-11-03 (11) — `Array#sum` on a float array is Neumaier-compensated (1 DIFF→PASS)

## Measurement first

CRuby's `Array#sum` on floats is compensated, and the exact rule was measured
before writing any Crystal:

- a naive left fold gives `0.6000000000000001` for `[0.1, 0.2, 0.3]` and
  `0.9999999999999999` for ten `0.1`s — the two `test_array_sum_kahan` lines
  that differed;
- Kahan's `c = (t - sum) - y` still misses `[1e16, 1.0, -1e16]` (answers 0.0,
  CRuby 1.0) and 12 of 200 random arrays;
- **Neumaier's** branch — `c += |sum| >= |x| ? (sum - t) + x : (x - t) + sum`,
  answering `sum + c` — matches CRuby on all of them, including the seed
  (`sum(1.0)`) and block (`{ |x| x * 2 }`) forms.

Crystal's `Array#sum` is the naive fold, so `test_array_sum_kahan` printed the
drifted values.

## Change

A gated arm for `sum` on a receiver whose analyzer type is `TY_FLOAT_ARRAY`,
with no argument or a FLOAT seed, and (for the block form) a block whose tail
type is Float: emit `sp_sum_f(recv[, seed])` with the block. `uses_sum_f` appends
four overloads (no seed / seed / block / seed+block) implementing the measured
Neumaier fold and answering `sum + c`.

An Integer seed is deliberately excluded: Ruby keeps an Integer answer for an
empty array, and that shape belongs to the separate `test_array_sum_float_init`
rung (an INT array with a float seed, still BUILDFAIL on the boxed-receiver path).
A user class's own `sum` keeps its method.

## Result

`test_array_sum_kahan` is byte-identical to CRuby. A generated 21-array probe
(84 sums across no-seed, float-seed, block and seed+block forms, including
`[1e16, 1.0, -1e16]` and `[1e-20, 1.0, -1.0]`) is byte-identical. Manifest delta
is 9 programs; all re-run: four held PASSes stay PASS, the target goes
**DIFF→PASS**, four BUILDFAILs stay BUILDFAIL, 0 regressions.

Counts at HEAD: PASS **1,512** expected, DIFF 58, 1 row owed.
