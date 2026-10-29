# 2026-10-29 — `Comparable#between?` (String/Symbol) and `Symbol#clamp` (+2 PASS)

## Probe

Crystal has no `between?` on anything, and its `Comparable#clamp(min, max)`
**does not raise** when `min > max`:

```crystal
def clamp(min, max)
  return max if !max.nil? && self > max
  return min if !min.nil? && self < min
  self
end
```

CRuby's clamp compares `min <=> max` first and raises
`ArgumentError.new("min argument must be less than or equal to max argument")`.
CRuby's `between?` is `(self <=> min) >= 0 && (self <=> max) <= 0` with a short
circuit, and a bound of the wrong class raises
`ArgumentError.new("comparison of String with 99 failed")` (the bound's
`to_s`/`inspect` form).

Crystal's `String#<=>` and `Symbol#<=>` both exist and agree with Ruby.

## Landed

- `between?` on a String/StrBuf receiver with String/nil bounds, and on a Symbol
  receiver with Symbol/nil bounds, through gated helpers that reproduce the
  short circuit and the exact ArgumentError text. A bound whose static type is a
  **union** keeps the refusal: it may be a comparable String at run time, and
  raising for it would be a hidden divergence (`str_between_nil_bound`'s
  `x = nb(0)` then `x = 5 if …` is exactly that shape, so it stays refused, as
  does `str_between_boxed_bound`).
- `clamp` on a Symbol receiver with Symbol bounds: the helper checks
  `min <=> max` first and raises Ruby's message, then returns the bound or the
  receiver.

## Measured

All 75 corpus programs mentioning `between?`/`clamp`:

| old → new | programs |
|---|---|
| REFUSED → PASS | 2 (`test_matchdata_value_varargs_symstr`, `test_symbol_clamp`) |
| anything → worse | 0 |

Manifest: exactly those two NEW-EMIT (no CHANGED row — no already-emitted
program used either arm). `symbol_clamp` first measured as a REFUSED→DIFF on the
missing clamp message; the clamp helper closed it.

Expected adopted-relative: **PASS 1,094**, DIFF 70, BUILDFAIL 351, REFUSED
6,422.
