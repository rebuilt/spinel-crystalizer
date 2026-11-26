# Ruby's Float#round: the value is the shortest decimal that identifies it
# (exactly what Float#to_s prints -- the model Ruby's own round uses),
# rounded to `nd` digits with ties away from zero.  Crystal's Float#round(nd)
# rounds the exact binary value with banker's rounding, so `1.005.round(2)`
# answers 1.0 and `2.5.round` answers 2 where Ruby answers 1.01 and 3.
def sp_flt_dec(x : Float64, nd : Int64) : Float64
  return x if !x.finite? || x == 0.0
  return x if nd > 400 || nd < -400 # no decimal reaching that far ever rounds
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
