# 2026-10-25 — `String#inspect` needs the Unicode category table

- Date: 2026-10-25 (iteration 19)
- Corpus key: `test_string_inspect_nonprint_unicode` (was string-faces / fixable)
- Hypothesis: a small fix could align Crystal's inspect with CRuby's.
- Cheapest discriminating test: compare Ruby and Crystal on each character class
  in the program, then check whether Crystal exposes a general-category API.

## Evidence

```
char          Ruby inspect      Crystal inspect   category
U+0080        "\u0080"          "\u0080"          Cc  (agrees)
U+009F        escaped           escaped           Cc  (agrees)
U+2028/2029   escaped           escaped           Zl/Zp (agrees)
U+200B        raw               escaped           Cf
U+FEFF        raw               escaped           Cf
U+00AD        raw               escaped           Cf
U+00A0        raw               escaped           Zs
U+3000        raw               escaped           Zs
U+0378        "\u0378"          raw               Cn
U+E0080       "\u{E0080}"       raw               Cn
emoji/é       raw               raw               (agrees)
```

CRuby escapes exactly **Cc, Zl, Zp, Cs, Cn**; everything else — including Cf and
Zs — prints raw. This is the same predicate as the C runtime's
`sp_cp_inspect_escapes` (`lib/sp_str_cold.c`), which reads the generated
general-category runs in `lib/regexp/re_prop.h`.

Crystal's `Char#printable?` is `!control? && (!whitespace? || self == ' ')`.
That escapes Cf/Zs (Ruby prints raw) and prints Cn raw (Ruby escapes) — the two
sets differ in both directions, and Crystal exposes no general-category API
(`Char` has only letter?/number?/whitespace?/control?/mark?/case predicates), so
no composition of them reproduces Ruby.

## Cost of the real fix

The data already exists in this repo: `re_prop_gc_runs` has 4,144 runs; merging
adjacent escape-category runs gives **738 intervals** for {Cc,Zl,Zp,Cs,Cn}
(~14 KB of Crystal source). The seam is the other half: Crystal's `p`/`inspect`
use `String#inspect`, so the emitter must route statically-String `p`/`inspect`
through a helper (wide manifest churn) or reopen `String#inspect` in the
generated program.

## Conclusion: reclassify structural, park in BLOCKERS

This is a data port plus an emission seam, not a message/typo fix. The row is
now `string-faces / structural`; `BLOCKERS.md` records the 738-interval port and
the two candidate emission seams as the unblock experiment.

The other string-faces row (`test_string_to_i_signed_minimum`) was fixed in
iteration 18.
