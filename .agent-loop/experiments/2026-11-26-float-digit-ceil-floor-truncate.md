# n128 — Float#ceil/floor/truncate(ndigits) on the DECIMAL model (iteration 102)

## Measured bug at HEAD (84001e1cb)

`src/codegen_crystal.c` 55229-55260 — the three unconditional prelude helpers
`sp_flt_ceil` / `sp_flt_floor` / `sp_flt_truncate(x : Float64, n : Int64)` scale
by `10.0 ** n` and convert with bare `.to_i` / `.ceil` / `.floor`:

    (x * f).to_i / f      # truncate, n >= 0   -> Crystal .to_i is Int32

`sp_flt_truncate(0.5, 17)`: `0.5 * 1e17 = 5e16` overflows Int32 -> **raise
OverflowError**, where CRuby answers `0.5`.  The same conversion at the emitter
arm line 42883 (`if (want_int) buf_puts(b, ".to_i");`) truncates Ruby's Integer
answer to Int32 for any magnitude >= 2**31 (`1e15.ceil(-5)`).  The gated
`sp_flt_nd_*` siblings (60256-60296) clamp at |n| > 308 but still scale the
BINARY value (`(x * f).ceil / f`), the model iteration 101 (n127) just proved
wrong for `round`.

## Hypothesis

n127's `sp_flt_dec` (the shortest-decimal digit machine, gated on `uses_flt_dec`)
models Ruby's `ceil`/`floor`/`truncate` too, with a mode: keep the first
`m = p + nd` significant digits and

  round    +1 unit when the first dropped digit is >= '5'   (n127)
  truncate never add
  ceil     +1 unit when any dropped digit is nonzero, only when x > 0
  floor    +1 unit when any dropped digit is nonzero, only when x < 0

(applied to `x.abs`, sign restored at the end), plus Ruby's class rule
(ndigits > 0 answers Float, <= 0 answers Integer).

## Experiment plan

1. `n128-grid.rb` — CRuby 4.0.9 oracle: value + class + sign of zero for
   ceil/floor/truncate/round over ~20 magnitudes x ~14 ndigits.
2. `n128-cr-head.cr` — the three HEAD helpers verbatim + a driver: which rows
   crash / disagree.
3. `n128-cr-dec.cr` — the proposed digit-string helper: byte-diff vs the oracle.

## Result

(to be filled)

## Decision

(to be filled: Option B = gated new helpers, the three unconditional ones left
byte-identical (0-churn, dead code) vs Option C = remove/relocate (whole-corpus
manifest delta, 2,423 programs to re-measure).)
