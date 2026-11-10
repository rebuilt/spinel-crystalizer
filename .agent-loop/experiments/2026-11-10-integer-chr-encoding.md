# 2026-11-10 — `Integer#chr(encoding)`

Item: M3, iteration 862. Frontier: `test_poly_int_chr_encoding` (the seam
iteration 861 exposed).

## Measured shape

```ruby
cs = cs.map { |n| n.chr(Encoding::UTF_8) }
x = [300, "a"].first
p x.chr(Encoding::UTF_8)
p [65, "a"].first.chr(Encoding::US_ASCII)
```

Crystal's `Int#chr` takes NO argument and answers a Char; Ruby's
`Integer#chr(enc)` answers a String in that encoding. All three receivers are
analyser-`poly` (the emitted Crystal type is `Int64`), and Ruby error texts
(probed against the CRuby 4.0 oracle):

- `300.chr(Encoding::US_ASCII)` → `RangeError: 300 out of char range`
- `0xD800.chr(Encoding::UTF_8)` → `RangeError: invalid codepoint 0xD800 in UTF-8`
- `-1.chr(Encoding::UTF_8)` → `RangeError: -1 out of char range`

(Crystal has no `RangeError` class of its own; the prelude defines it when
`uses_range_error` is set.)

## Change

- A one-argument `chr` on an Integer/poly/unknown receiver whose argument names
  UTF-8 or US-ASCII (`Encoding::<member>` with no lexical namesake, or a String
  literal) emits the gated `sp_int_chr_enc(recv, "<name>")`; any other
  encoding argument is a named refusal ("Integer#chr with an encoding the
  backend cannot name").
- `sp_int_chr_enc` reproduces Ruby's value (US-ASCII is a single byte, UTF-8 the
  codepoint as a character) and all three RangeError texts including the
  surrogate case.

## Result

`test_poly_int_chr_encoding` BUILDFAIL→**PASS** (6 lines byte-identical).
Manifest delta is exactly that program. A probe program for the three error
paths is byte-identical to CRuby. No PASS regression, no new DIFF.

Counts at HEAD: PASS **1,780**, DIFF 32, EXITDIFF 2, BUILDFAIL **189**, REFUSED
**7,156** (9,159 programs).
