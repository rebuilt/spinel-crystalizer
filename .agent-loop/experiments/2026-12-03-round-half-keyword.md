# 2026-12-03 — `round(half:)` and the rounding methods' keyword rejection

## Why

The `keyword-argument hash in a positional position` bucket has 54 sole-obstacle
programs. Split by the call shape, the largest single family is the rounding
tie-break keyword: 7 programs (`float_round_half`, `float_round_half_mode`,
`float_round_digits_cruby`, `round_half_mode`, `issue_3047`, `issue_3047b`,
`rational_round_inferred_plan`).

## Discriminating probes

`ruby /tmp/probe*.rb` (CRuby 4.0.9) measured

- `half:` takes `:even`/`:up`/`:down`, case-insensitively as a Symbol or a
  String; nil is the default (up); anything else raises
  `ArgumentError: invalid rounding mode: <text>`.
- `Integer#round(half:)` with no digit count answers the receiver without even
  reading the keyword (`1.round(half: :bogus)` is `1`); with a digit count the
  mode is validated (`1.round(0, half: :bogus)` raises).
- `floor`/`ceil`/`truncate` take no keywords at all: `2.5.floor(half: :up)`
  passes the hash as ONE positional argument and raises
  `TypeError: no implicit conversion of Hash into Integer` (Rational:
  `TypeError: not an integer`); a digit count beside it is
  `ArgumentError: wrong number of arguments (given 2, expected 0..1)`.
- Float tie semantics are the scaled-product ones, not the shortest decimal:
  `2.345.round(2, half: :even)` is `2.35` because `2.345*100` is
  `234.50000000000003`; `0.125.round(2, half: :even)` is `0.12` because
  `0.125*100` is exactly `12.5`.
- `65.99.round(-1, half: :even)` is `60`, NOT `70`: `numeric.c flo_round`
  converts the float to an Integer first for a negative digit count, then runs
  `Integer#round` (so the .99 is already gone).

The algorithms were read from `ruby/ruby` master `numeric.c` (`flo_round`,
`rb_float_ceil/floor`, `float_round_overflow/underflow`, `int_round`) and
`rational.c` (`nurat_round_*`, `f_round_n`, `rb_flo_round_by_rational`).

## Crystal-side experiment

`/tmp/exp/round-half/half4.cr` and `digit.cr` implement the same code the
runtime now emits and compare against generated CRuby answer sets
(`cases2.txt` 2,148 rows, `cases3.txt` 1,125 rows):

```sh
ruby gen2.rb && crystal run half4.cr > got4.txt && diff cases2.txt got4.txt
ruby gen3.rb && crystal run digit.cr > gotd.txt && diff cases3.txt gotd.txt
```

- `half4.cr`: 0 diffs over Float nd 0..22 × 3 modes, Rational nd -3..3 × 3
  modes, Integer nd -3..0 × 3 modes (after the two fixes below).
- `digit.cr`: the only diffs are (a) `%.17g` spelling of `Infinity` (`Inf` vs
  `inf`) and (b) a non-finite receiver at ndigits >= 15, where CRuby raises
  `FloatDomainError` through its rational route and the pre-existing helper
  always answered the value itself (unchanged here).

Two traps the comparison caught:

1. C's `frexp` exponent arithmetic TRUNCATES toward zero (`-13/4 == -3`);
   Crystal's `//` floors (`-13 // 4 == -4`), which moved the underflow
   threshold by one and turned `(-0.0001).ceil(3)` into `0.0` instead of
   `-0.0`. Fixed with `tdiv`.
2. CRuby's Float `ceil`/`floor`/`truncate` at a positive digit count round the
   SCALED PRODUCT (`ceil(66471.846*1000)/1000` is `66471.847`), not the shortest
   decimal. The existing `sp_flt_digit` used a shortest-decimal cut and
   answered `66471.846`, which only surfaced once `float_round_digits_cruby`
   stopped being refused. It is now the numeric.c formula (scaled product below
   DBL_DIG, exact Int128 rational past it, Integer route at nd <= 0).

`SpRational#floor(nd)`/`#ceil(nd)` also answered a `(3/1)` Rational at
`nd == 0` where CRuby answers the Integer `3`; both now delegate to the
no-argument form at zero (as `#truncate` already did).

## Result

Manifest delta: 42 programs (7 newly emitted, the 35 rational/digit users whose
helper text changed). All 42 were re-built and compared: **8 REFUSED->PASS**
(the 7 above plus `test_truncate_module_method`), 0 PASS regressions, 0 new
DIFF, 3 pre-existing BUILDFAILs unchanged.

HEAD: 2,636 PASS / DIFF 37 / EXITDIFF 2 / BUILDFAIL 142 / REFUSED 6,342
(the run after this lands should confirm; 2,816 emitted).
