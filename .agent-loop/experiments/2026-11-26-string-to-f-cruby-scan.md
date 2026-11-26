# 2026-11-26 — iteration 99: Ruby's `String#to_f` scan (words, `__`, overflow)

## Why this item

The handoff's Item A is the M3 BUILDFAIL frontier. The 84 BUILDFAIL rows were
re-screened at HEAD (`/tmp/screen99`, all 84 rebuilt): every one is still live,
the largest cluster is TWO programs (the `Hash(…)#[]=` value-kind pair), and 82
are singletons. The singletons' build errors are all representation rungs
(the parked boxed-container / class-value / union-member / frozen models), or a
`not_nil!` the emitter has already begun to close, or a literal whose bytes
cannot be written in a Crystal string literal. A fresh sole-obstacle histogram
over the 6,736 REFUSED programs (`/tmp/whys99.txt`, 3,106 records) is, in order:
poly/unknown ivar 94, `rescue NoMethodError` 64, immutable-String `<<` 35,
`rescue TypeError` 34, class-body side effects 32, proc 27, lambda 27,
keyword/rest params 23, pattern matching 22. **None of those is one item** (the
rescue operand family needs a runtime class-name dispatch lowering of `rescue`;
the two 4-seam programs triaged this turn are recorded in STATE). So per Item
A.2's fallback: land a **measured latent divergence** instead.

## The divergence

The prelude spells every String→Float conversion through one helper,
`sp_to_f_arg(s : String)`, whose body was `s.delete('_').to_f64(strict: false)
rescue 0.0`. That disagrees with CRuby 4.0.9 on three shapes (probe:
`/tmp/exp/scan/n.rb`, `/tmp/exp/to_f/table.rb`):

| expression | CRuby | emitted |
|---|---|---|
| `"inf".to_f`, `"-Infinity".to_f` | `0.0` | `Infinity` |
| `"nan".to_f` | `0.0` | `NaN` |
| `"1e999".to_f` | `Infinity` | `0.0` |
| `"-1e999".to_f` | `-Infinity` | `0.0` |
| `"1__0.5".to_f` | `1.0` | `10.5` |
| `"1_".to_f`, `"1.e5".to_f` | `1.0`, `100000.0` | right by luck |

`crystal build`'s own `to_f64(strict: false)` accepts the words, rejects an
overflow, and treats `__` as a single separator; CRuby accepts neither word,
requires exactly one digit between underscores, and answers infinity for an
overflow (the float scan saturates and sets ERANGE).

## Experiment

Hypothesis: Ruby's scan is expressible in Crystal alone — scan the prefix
Ruby would consume, hand that text to `to_f64`, and derive Ruby's
under/overflow from the exponent the scan read.

Program: `/tmp/exp/to_f/helper.cr` = the candidate helper. Driven over the 66
values of `table.rb` (`core.cr` = helper + `VALS.each`) and compared with CRuby:

    cd /tmp/exp/to_f && ruby table.rb > ref.txt && crystal build --release core.cr && ./core.bin > got2.txt
    diff -u ref.txt got2.txt   →   ALL-IDENTICAL

The table covers: the words in all six spellings and signs, hex float, `__`
and leading/trailing/doubled `_`, empty/fraction-only forms, dot-with-no-exp,
`.5`, `0000.5`, huge/normal/small exponents, denormals (`1e-323`, `1e-322`),
Inf/NaN inputs and outputs, `"1.7976931348623157e309"`, `"0.1e-9"`, junk,
trailing junk, whitespace and `\t\n`, and the non-ASCII prefix/suffix forms.

Design of the helper (all gated inside the `uses_conv_any` prelude block, so
only conversion programs re-emit):
1. scan Ruby's grammar with **explicit loops** (Crystal's regex engine has no
   look-behind, so the "`_` must sit between digits" rule cannot be a pattern:
   `\A[ \t\n\v\f\r]*([+-]?)(?:((?:\d(?:_\d)*(?:\.\d(?:_\d)*)?|\.\d(?:_\d)*)...`
   — that variant was built and measured: it got `1__0.5` *more* wrong, 105.0);
2. the fraction's `.` is consumed only when a digit **or a valid exponent**
   follows, which is why Ruby answers 100000.0 for `"1.e5"` and 1.0 for `"1.";
3. `text = s[0, i]` with `_` deleted → `text.to_f64`; the only rescue path is
   overflow/underflow, where the sign, the digit count, the leading zeros and
   the exponent give the decimal point Ruby used:
   `dp = (digs > lead ? digs - lead : -fz) + (expneg ? -expv : expv)`,
   `dp > 309` → Ruby's ±Infinity, otherwise 0.0. Denormals parse (Crystal
   returns `9.99988867182683e-323` for `1e-323`), so they need no special case.

## Result / conclusion

Verified table-driven. **Landed** as the new `sp_to_f_arg(s : String)` body
(plus two small `private def`s) in the gated conv block; the `SpStr` overload
and `sp_to_f_any`'s fallback keep delegating to it, so a poly/union receiver
gets the same answer. `Kernel#Float(str)` is a **separate** path
(`sp_float_parse`, which already refuses the words) and was not touched.

A second table (`table2.rb`, 19 harder forms: `"9"*400`, `"0."+"0"*400+"1"`,
`1e-308`, `"4.9e-324"`, `"-"+"1e400"`, `"1_1e1_0"`, `"\v\f 7.5"`, `"\r7"`) is
also **ALL-IDENTICAL**.

Landed as the new `sp_to_f_arg(s : String)` body, plus the two `private def`s
and `sp_str_to_f`, in the `uses_conv_any`-gated block. The emission manifest
delta is **exactly 92 programs, the same set before and after** (no program
changed its emitted/refused status) — the conv-gated users — and all 92 were
re-run through the corpus harness: **84 PASS / 7 BUILDFAIL / 1 DIFF, zero
transitions** against `test/crystal_corpus_baseline.txt`.

Expected PASS gain: **0**. The rung is honesty, not count: no corpus program
asks a word, `__` or an overflow `to_f`. The ledger case
`string_to_f_scan` in `scripts/crystal_difference_test.sh` pins the fifteen
forms so this cannot regress silently.

Correction to an earlier reading (recorded so nobody re-chases it): the
denormal text `9.99988867182683e-323` seen for `1e-323` in a first probe came
from **Crystal's compile-time literal parser**, not from `to_f64` at run time —
`sp_str_to_f("1e-323")` answers `1.0e-323` exactly as CRuby does, and
`"1e-400"` answers `0.0`. There is no known residual in the String→Float scan.

Not touched: `Kernel#Float(str)` (`sp_float_parse` / `sp_float_clean`), which
is a stricter path of its own and already refuses the words.

## Files
- `src/codegen_crystal.c` — conv prelude: `sp_to_f_arg(s : String)` body,
  `sp_str_to_f`, `sp_fto_run`, `sp_fto_digit`.
- `scripts/crystal_difference_test.sh` — new `expect_agree` case
  `string_to_f_scan`.

## Probes that found NO divergence (do not re-probe)

Run against CRuby 4.0.9 through the emitted-and-built form during this turn's
frontier screen, each byte-identical or already refused by name:
self-returning iterators in VALUE position (`times`, `upto`, `downto`, `step`,
`each_*`, `chars`, `bytes`, `combination`, `permutation`, `zip`, `cycle`);
String special-set syntax (`count`/`delete`/`squeeze`/`tr` with ranges, `^`,
`\`); `sub`/`gsub` Ruby-only backreferences (`\k<1>`-style names already
handled, unknown escapes refused by name); `tr_s` (refused); `bsearch`,
`Integer#digits`, `String#sum`, `center` (refused); `String#to_i` scanning
(including `_` and base prefixes — the `sp_int_scan` rung already matches).
