# n223 — `Kernel#Integer`/`#Float` with `exception:` and a negative radix

Date: 2026-12-03 (iteration 38 of the 2026-12-03 run)

## Horizon (re-survey)

The sole-obstacle histogram (`scripts/crystal_obstacle_survey.sh`, refreshed
twice from the same binary: 2,250 sole-obstacle programs) leaves the frontier's
biggest families measured and parked:

- 460 `method 'X' is not in the Crystal subset` — a long tail headed by `proc`
  (49), `Complex` (31, the value model), `class`/`method` (class values), FFI
  (42), `b` (17) and `define_method` (12).
- 208 rescue-class clauses — measured dead at iteration 964 (42 wrong answers
  for 17 gains).
- 170 poly/unknown ivars — the boxed-ivar model (`CR_POLY_IVARS` is 0).
- 80 pattern matching, 80 lambda/proc, 66 Int64 overflow, 57 immutable-String
  `<<` — each a whole model.

Two candidates were measured and rejected this turn:

1. **`String#b` as the receiver** (17-24 sole programs). Gated on a definite
   String/StrBuf receiver, emitted as the receiver's bytes. Result over the 9
   newly emitted programs: **2 PASS, 4 REFUSED→DIFF, 3 BUILDFAIL**. The four
   DIFFs are exactly the binary-tag semantics the emitted String does not carry
   (`"".b.chars`, `"".b.inspect` of invalid UTF-8, `split` on invalid UTF-8,
   byte-offset index). A REFUSED→DIFF is not landable, so the arm was reverted;
   only `.b`-in-`==`/range-slice shapes are tag-neutral, and that is one gain.
2. **The `… not SpStr` slot family** (8 programs / 7 seams) — each program needs
   at least two of the parked pieces (the transitive `String | SpStr` slot, the
   boxed-shovel handle), as re-measured for `test_share_stub_raise_target_handle`
   (hand-widening the setter still prints `"t"` for CRuby's `"t?"`).

## The rung

`Kernel#Integer`/`#Float` refused every `exception:` call ("that needs a
nilable result type"). CRuby's answers were probed over 25 shapes:

```
Integer("abc", exception: false)        -> nil
Integer("12", exception: false)         -> 12
Integer("ff", 16, exception: false)     -> 255
Integer([1] / nil / true, exception: false) -> nil      (no ArgumentError)
Integer("12", 99, exception: false)     -> ArgumentError "invalid radix 99"
Integer(nil, 99, exception: false)      -> nil          (the radix checks a String only)
Integer(Rational(-3,2), exception: false) -> -1
Integer("0x1f", -16) -> 31   Integer("31", -16) -> 49
Integer("017", -10) -> 15    Integer("08", -10) -> ArgumentError
Integer("0b11", -2) -> 3     Integer("1_0", -2) -> 2
Integer("0x1f", -1) -> 31    Integer("017", -1) -> 15    (-1 is base 0)
```

So a NEGATIVE base means: the digits are read in base `|base|`, and the same
`0x/0b/0o/0d`/leading-`0`-is-octal prefix detection base 0 performs OVERRIDES
it; `-1` is base 0 exactly. The invalid-radix message names the ABSOLUTE value.

## Implementation

- `sp_int_scan` gains an `autod` flag: a negative base is negated (with `-1`
  folded to 0) and then takes the base-0 prefix block with the `|base|` as its
  default; the generic invalid-radix check accepts the negative spelling.
- `sp_int_conv_opt(v, base = nil) : Int64?` and
  `sp_float_conv_opt(v) : Float64?` rescue ArgumentError/TypeError/
  FloatDomainError to nil, and the Integer arm pre-checks the radix on the
  String path so `Integer(s, 99, exception: false)` still raises.
- `sp_int_conv`/`sp_float_conv` gain an `SpRational` overload (in a program that
  carries the value) — CRuby's conversions call its `to_int`/`to_f`.
- The emitter claims a trailing `KeywordHashNode` with exactly one literal
  `exception:` key; any other keyword shape keeps the refusal.

## Measurement

Probe `/tmp/exp/n223/probe/k1.rb` (22 shapes) is byte-identical to CRuby.

Corpus: the manifest delta is exactly 108 programs (the helper block is shared,
so every Integer()/to_i user re-emits; 4 programs change from refused to
emitted). A targeted run of all 108 reports **99 PASS, 1 DIFF, 8 BUILDFAIL**
with the only transitions:

```
REFUSED -> PASS      test_integer_leading_zero_octal
REFUSED -> PASS      test_kernel_integer_float_convert
REFUSED -> PASS      test_rational_kernel_lenient
REFUSED -> BUILDFAIL test_integer_conversion_of_nilable   (next seam: Int#to_i is Int32)
```

0 PASS regressions, 0 new DIFF. `test_kernel_integer_negative_radix` keeps its
refusal: its only remaining call is `Integer(RadixDigits.new, -10)`, the
`to_str` conversion protocol, not the radix.
