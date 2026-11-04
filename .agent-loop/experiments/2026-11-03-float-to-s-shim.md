# 2026-11-03 — a `Float64#to_s` shim pads Ruby's two-digit exponent (1 DIFF→PASS)

## Item

`test_interp_single_buffer` (the float-format family): Ruby's `Float#to_s` writes
at least TWO exponent digits (`1.0e-05`) where Crystal writes one (`1.0e-5`). The
rule is EXACT in one direction — Ruby never writes a single-digit exponent — so
padding is always Ruby's answer and never changes a value's digits.

## Why iteration 568's call-site hooks were wrong, and what replaced them

568 rewrote the render SITES (`p`/`puts`/`print` args, interpolations, explicit
`to_s`) through a `sp_flt_s(x)` helper. That fixes the target but regresses 19
programs, because the helper answers a String where the site may need the VALUE
(e.g. `p`/`puts` interact with the array/nil rendering arms).

The padding is a RENDER-ONLY fact, so it belongs to the type: a gated reopen

```crystal
struct Float64
  def to_s(io : IO) : Nil
    s = String.build { |b| previous_def(b) }
    e = s.rindex('e')
    if e && e + 2 < s.size && (s[e + 1]? == '+' || s[e + 1]? == '-') &&
       s.size - e - 2 == 1
      io << s[0, e + 2] << '0' << s[e + 2..]
    else
      io << s
    end
  end
  def to_s : String
    String.build { |b| to_s(b) }
  end
end
```

emitted ONCE when the program renders a Float anywhere (a print position, an
interpolation, or an explicit `Float#to_s` — the same three detections, now used
only to set a flag). `previous_def` reaches Crystal's own formatter, and the
no-arg `to_s` override is needed because Crystal's `Float64#to_s : String` does
not route through `to_s(io)`.

## Measured

Probe (`p 1.0e-5`, `p 1.5`, `p 1.0e-15`, `p 1.5e+20`, `puts "i=#{1.0e-5}"`,
`puts 1.0e-5.to_s`, `2.5e-7.to_s`) is byte-identical to CRuby.

Manifest delta is 81 programs; all were re-run through the corpus harness against
the adopted baseline: exactly ONE transition, `test_interp_single_buffer`
**DIFF→PASS**, and **ZERO regressions**. Its inventory row is owed.

## Residual

`test_float_to_s_fixed_1e15` still differs: it needs the fixed-vs-scientific
THRESHOLD too (Ruby prints a 16-digit fractional value in plain decimal where
Crystal goes scientific), which is a separate rule from the exponent width.
