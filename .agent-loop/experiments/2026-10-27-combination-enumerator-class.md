# 2026-10-27 — the Enumerator class of a blockless combination

- Date: 2026-10-27 (iteration 8 / loop 158)
- Item: `test_combination_returns_enumerator` (BUILDFAIL after iteration 7's
  combinatorics rename).
- Ruby: `[1,2,3].combination(2)` without a block returns an **Enumerator**;
  Crystal's `combinations(2)` answers the eager Array of Arrays. The program
  prints `.class`, so the two can never agree without an Enumerator model.
- A full runtime port of `combination`/`permutation`/`repeated_*` (Int64-safe,
  since Crystal's own `Array#combinations` fails to type-check for Int64) was
  written and measured: it fixed the build and `test_array_combination*` still
  passed, but `test_array_nil_bit_after_shift_and_backtrack` — previously REFUSED
  because of the missing method — then built and CRASHED at its computed-index
  array gap store (`a[2 + n] = 2.5`), turning a named refusal into a DIFF. That
  is the parked nil-extension representation rung, not something to expose
  silently, so the port was reverted.

## Change

The `.class` of a blockless `combination`/`permutation`/`repeated_*` call is now
refused by name:

> the class of a blockless combination/permutation (Ruby answers Enumerator; the
> eager Array has no Enumerator class)

This converts the program from a build error back into a precise named refusal,
and leaves the nil-bit program's refusal in place.

## Result

```
test_combination_returns_enumerator  BUILDFAIL -> REFUSED
```

Manifest changed for exactly that program (1,353 emitted / 6,586 refused).
Adopted-relative counts: PASS 972, DIFF 71, BUILDFAIL 304, REFUSED 6,586 (true
PASS 976 with the four verified timeouts).
