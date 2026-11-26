# n128 driver B: the proposed decimal-model helper, same driver form as
# n128-head.cr so the two can be diffed against the CRuby oracle directly.

# Ruby's Float#round/ceil/floor/truncate(ndigits): the value is the shortest
# decimal that identifies it (exactly what Float#to_s prints); keep the first
# m = p + nd significant digits and add one unit at 10^-nd when
#   mode 0 round     the first dropped digit is >= '5'
#   mode 1 ceil      any dropped digit is nonzero and x > 0
#   mode 2 floor     any dropped digit is nonzero and x < 0
#   mode 3 truncate  never
def sp_flt_digit(x : Float64, nd : Int64, mode : Int64) : Float64
  return x if !x.finite? || x == 0.0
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
    p = -lead
    sig = (fp[k..] || "")
  else
    p = ip.size
    sig = ip + fp
  end
  while sig.ends_with?("0") && sig.size > 1
    sig = sig.rchop('0')
  end
  d = sig
  p = epos ? ((t[(epos + 1)..] || "").to_i) + 1 : p
  neg = (1.0 / x < 0.0)
  m = p + nd
  if m <= 0
    # rounding at or above the top digit: the answer is 0 or one unit at 10^-nd
    add = case mode
          when 0 then m == 0 && d[0] >= '5'
          when 1 then !neg
          when 2 then neg
          else        false
          end
    if add
      u = 10.0 ** -nd
      return neg ? -u : u
    end
    return 0.0
  end
  cs = d[0, m].chars
  # the shortest digits carry no trailing zero, so a dropped digit exists only
  # when m < d.size, and it is then nonzero -- that is ceil's and floor's rule
  add = case mode
        when 0 then m < d.size && d[m] >= '5'
        when 1 then m < d.size && !neg
        when 2 then m < d.size && neg
        else        false
        end
  if add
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
  while cs.size < p
    cs << '0'
  end
  if nd <= 0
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
  y = neg ? -y : y
  return nd <= 0 && y.abs < 9.0e18 ? y.to_i64.to_f64 : y
end

def fbits(x : Float64) : String
  pointerof(x).as(UInt64*).value.to_s(16).rjust(16, '0')
end

def mode_of(m : String) : Int64
  case m
  when "round"     then 0_i64
  when "ceil"      then 1_i64
  when "floor"     then 2_i64
  else                  3_i64
  end
end

ARGV.each do |line|
  m, xr, ns, kind, val = line.split('|', 5)
  n = ns.to_i64
  x = xr.to_f64
  begin
    y = sp_flt_digit(x, n, mode_of(m))
    if n <= 0
      puts "#{m}|#{xr}|#{ns}|I|#{y.to_i64}"
    else
      puts "#{m}|#{xr}|#{ns}|F|#{fbits(y)}"
    end
  rescue ex
    puts "#{m}|#{xr}|#{ns}|E|#{ex.class.name}"
  end
end
