# n127 — Float#round must round the DECIMAL value, ties away from zero

Date: 2026-11-26 (iteration 101). Oracle: ruby 4.0.9.

## Hypothesis

The emitter rounds a Float through Crystal's `Float#round` (exact binary
value, banker's default) or through a power-of-10 scaling with `:ties_away`,
so every value whose binary encoding sits just under a decimal tie answers
wrong: `1.005.round(2)` → `1.0` (Ruby `1.01`), `2.5.round` → `2` (Ruby `3`),
`0.05.round(1)` → `0.0` (Ruby `0.1`), `2.675.round(2)` → `2.67` (Ruby `2.68`).

## Model

Ruby's `Float#round` rounds the value's SHORTEST DECIMAL — exactly what
`Float#to_s` prints (this is documented in Ruby's own round docs) — with ties
away from zero. So `sp_flt_dec(x, nd)` parses `x.abs.to_s` (fixed "25.0" and
exponential "1.0e-10" forms), rounds that digit string at place `nd`, applies
away-from-zero on the digit `>= '5'`, and re-parses. `to_s` is already
shortest-round-trip in Crystal, so the digit string IS Ruby's decimal.

ndigits <= 0 answers Ruby's Integer class: the literal arm appends `.to_i64`
and the helper folds `y.to_i64.to_f64` only when `y.abs < 9.0e18`; a magnitude
that needs a Bignum crashes in `.to_i64` (pre-existing residual: HEAD crashed
there too). Crystal's `Float#to_i` is Int32 — the helper uses `to_i64.to_f64`.
The DYNAMIC-ndigits wrapper `sp_flt_nd_round` answers `Float64 | Int64`
(`y = sp_flt_dec(x, n); n <= 0 ? y.to_i64 : y`) because `rnd(x, 0).class` is
Integer — a first cut without the fold regressed `test_float_round_truncate_
ndigits` PASS -> DIFF, fixed before landing. An early `return x if nd > 400 ||
nd < -400` guard was measured and REMOVED: Ruby answers `rnd(1.23, -400) == 0`,
which the m <= 0 branch already gives; with the guard it answered 1.23->1.

Signed zero: a negative value rounding to zero answers POSITIVE zero
(measured: `(-1e-10).round(3)` → `0.0`, `(-0.5).round` → `1`). `-0.0` rounds
to `-0.0` in both. Above-granularity negatives (`-0.04.round(1)`) keep
Crystal's positive zero — a measured, accepted residual (corpus: none).

Scope: `round` ONLY. `ceil`/`floor`/`truncate` keep HEAD's helpers; their
exact-binary model is a separate (documented) residual, and HEAD's
`sp_flt_truncate` already crashes on `0.5.truncate(17)` (`.to_i` Int32
overflow) — a pre-existing next item.

## Verification (all re-run after an environment rollback wiped /tmp twice)

* Helper unit: `/tmp/exp/n127/gen_probe.py` builds `probe.cr` = helper + every
  probe value printed through it (nd in 3,2,1,0,-1,-3,17,20); `diff probe.ref
  got.out` — **all rows identical** (probe.ref regenerated from live CRuby).
* Emitter grid: `grid_Rb.rb` = every `R` row of the 4-op grid minus
  |x| >= 9e18 with nd <= 0 and the infinite values (Ruby's Bignum /
  FloatDomainError, pre-existing residual) — **245/245 rows byte-identical to
  CRuby** through `bin/spinel --target crystal` + `crystal build`.
  Before the fix the same grid differs on every tie row.
* `ceil`/`floor`/`truncate` rows unchanged (their helpers untouched).

## The helper (verbatim, embedded in the prelude under
## `uses_flt_dec || uses_round_neg || uses_flt_nd`)

```
# Ruby's Float#round: the value is the shortest decimal that identifies it
# (exactly what Float#to_s prints -- the model Ruby's own round uses),
# rounded to `nd` digits with ties away from zero.  Crystal's Float#round(nd)
# rounds the exact binary value with banker's rounding, so `1.005.round(2)`
# answers 1.0 and `2.5.round` answers 2 where Ruby answers 1.01 and 3.
def sp_flt_dec(x : Float64, nd : Int64) : Float64
  return x if !x.finite? || x == 0.0
  # Ruby's Float#to_s rendering: the shortest decimal that round-trips to
  # this Float64, fixed ("25.0") for ordinary magnitudes and "<d>[.<d>]e<expo>"
  # for extreme ones.  Collect its significant digits and the place of the
  # first one: d has p digits before the decimal point.
  t = x.abs.to_s
  epos = t.index('e')
  mant = epos ? t[0, epos] : t
  dot = mant.index('.')
  ip = dot ? (mant[0, dot] || "") : mant
  fp = dot ? ((mant[(dot + 1)..] || "")) : ""
  lead = 0
  if ip == "0"
    k = 0
    while k < fp.size && fp[k] == '0'
      lead += 1
      k += 1
    end
    p = -lead                        # first sig digit stands at 10^(-lead-1)
    sig = (fp[k..] || "")
  else
    p = ip.size
    sig = ip + fp
  end
  while sig.ends_with?("0") && sig.size > 1
    sig = sig.rchop('0')             # a bare ".0" carries no information
  end
  d = sig
  p = epos ? ((t[(epos + 1)..] || "").to_i) + 1 : p
  m = p + nd          # the first digit rounded off
  if m <= 0
    # rounding at or above the top digit: Ruby answers 0 or one unit at 10^nd
    # (a negative value that rounds to zero answers a POSITIVE zero, measured)
    if m == 0 && d[0] >= '5'
      return (1.0 / x < 0.0) ? -(10.0 ** -nd) : (10.0 ** -nd)
    end
    return 0.0
  end
  # keep d[0, m] as an integer, +1 when the first dropped digit is 5 or more
  # (the shortest digits carry no trailing zero, so that digit decides, with
  # ties going away from zero just as Ruby's do)
  cs = d[0, m].chars
  if m < d.size && d[m] >= '5'
    k = cs.size - 1
    while k >= 0
      s = (cs[k].ord - '0'.ord) + 1
      if s >= 10
        cs[k] = '0'
        k -= 1
      else
        cs[k] = (s + '0'.ord).chr
        break
      end
    end
    if k < 0
      cs.unshift('1')
      p += 1
    end
  end
  # render the kept digits as a fixed-point decimal with the point after p
  # of them, and read it back -- Crystal's Float rendering of the same double
  # prints the same shortest decimal Ruby's answer renders to.  The kept
  # digits stand at 10^(p-1) and below, so integer places past them are 0.
  while cs.size < p
    cs << '0'
  end
  # the first kept digit stands at 10^(p-1): with p <= 0 the fraction starts
  # with that many zeros before the first kept digit
  if nd <= 0
    # Ruby's ndigits <= 0 answer is an Integer; rounding a float never turns
    # a dropped digit into a nonzero one, so the dropped places can simply be
    # dropped here (keeping them as padding overflows the Int64 conversion
    # for magnitudes that Ruby's Bignum Integer answers happily)
    while cs.size > p
      cs.pop
    end
    cs << '0' if cs.empty?
  end
  while cs.size < p
    cs << '0'
  end
  ip = String.build { |b| cs.each_with_index { |c, n| b << c if n < p } }
  ip = "0" if ip.empty?
  fp = String.build { |b| (1..(-p)).each { b << '0' } if p <= 0 }
  fp += String.build { |b| cs.each_with_index { |c, n| b << c if n >= p } }
  y = (fp.empty? ? ip : ip + "." + fp).to_f64
  y = (1.0 / x < 0.0) ? -y : y
  # the emitter turns ndigits <= 0 into Ruby's Integer answer where Int64
  # holds it (its own gate); Crystal's to_i raises past that bound
  return nd <= 0 && y.abs < 9.0e18 ? y.to_i64.to_f64 : y
end
```


(Verified identical to `src/codegen_crystal.c`'s `sp_flt_dec` prelude
block; this listing omits only nothing material. Backup of the emitter file:
`.agent-loop/experiments/n127-codegen-backup.c` at the point of commit.)

## Residuals recorded

1. |value| >= 9e18 with nd <= 0: Ruby answers a Bignum Integer; `.to_i64`
   raises OverflowError (HEAD raised there too — no regression).
2. Infinity/NaN `round` raises where Ruby raises FloatDomainError for
   Infinity (Crystal OverflowError) — unchanged from HEAD.
3. Negative values that round to zero above the requested granularity
   (`-0.04.round(1)`) answer +0.0 (CRuby -0.0); exact-zero-value signs match.
4. ceil/floor/truncate(nd) keep the exact-binary model (out of scope);
   `sp_flt_truncate(0.5, 17)` overflows Int32 via `.to_i` — pre-existing
   crash, candidate for the next iteration.
