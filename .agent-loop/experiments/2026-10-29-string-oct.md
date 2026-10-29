# 2026-10-29 — `String#oct` (+2 PASS)

## Spec, probed first

CRuby's `String#oct` is a lenient `Integer(str, 8)`-style parse that also
auto-detects a base prefix. Probed exhaustively against CRuby:

| input | `.oct` | rule |
|---|---|---|
| `"777"` / `"17"` / `"1_0"` | 511 / 15 / 8 | bare digits are base 8 |
| `"010"` / `"07"` | 8 / 7 | a leading 0 stays octal (it is a digit) |
| `"0x1f"` / `"0X1F"` | 31 | hex prefix |
| `"0b101"` / `"0o77"` / `"0d99"` / `"0D9"` | 5 / 63 / 99 / 9 | binary / octal / decimal prefix, case-insensitive |
| `"-0b1010"` / `"+17"` | -10 / 15 | the sign precedes the prefix |
| `" 12 "` | 10 | leading whitespace only |
| `"08"` / `"09"` / `"0b2"` | 0 / 0 / 0 | the first invalid digit ends a number with no digits |
| `"1_000"` | 512 | single underscores between digits |
| `"1__0"` / `"1_"` | 1 / 1 | a double/trailing underscore ends the number |
| `"_7"` / `"0x"` / `"abc"` / `"- 7"` | 0 | no digits |

The helper accumulates in `Int128` (so an octal literal up to the 64-bit range
cannot wrap mid-parse) and converts with `to_i64!` (a value past 64 bits is the
analyzer's bignum gap, not this helper's).

## Measured

All 6 corpus programs mentioning `.oct`:

| old → new | programs |
|---|---|
| REFUSED → PASS | 2 (`test_string_oct_parse`, `test_str_oct_prefix`) |
| anything → worse | 0 |

The other four refuse earlier. Manifest: exactly those two NEW-EMIT. The first
emission used `if … then …` in expression position, which Crystal rejects
("unexpected token: then") — caught by building the two programs before the
gate; the helper now uses a `case` range.

Expected adopted-relative: **PASS 1,090**, DIFF 70, BUILDFAIL 349, REFUSED
6,428.
