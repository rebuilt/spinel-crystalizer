# n128 driver A: HEAD's three unconditional helpers, verbatim from
# src/codegen_crystal.c (sp_flt_ceil / sp_flt_floor / sp_flt_truncate), driven
# over the oracle grid the same way the emitter drives them.  Reads
# n128-grid_exact.out lines and answers with the same exact-bit form.

def sp_flt_ceil(x : Float64, n : Int64) : Float64
  if n >= 0
    f = 10.0 ** n
    (x * f).ceil / f
  else
    f = 10.0 ** (-n)
    (x / f).ceil * f
  end
end

def sp_flt_floor(x : Float64, n : Int64) : Float64
  if n >= 0
    f = 10.0 ** n
    (x * f).floor / f
  else
    f = 10.0 ** (-n)
    (x / f).floor * f
  end
end

def sp_flt_truncate(x : Float64, n : Int64) : Float64
  if n >= 0
    f = 10.0 ** n
    (x * f).to_i / f
  else
    f = 10.0 ** (-n)
    (x / f).to_i * f
  end
end

def fbits(x : Float64) : String
  pointerof(x).as(UInt64*).value.to_s(16).rjust(16, '0')
end

def model(m : String, x : Float64, n : Int64) : Float64
  case m
  when "ceil"      then sp_flt_ceil(x, n)
  when "floor"     then sp_flt_floor(x, n)
  when "truncate"  then sp_flt_truncate(x, n)
  else                  x
  end
end

ARGV.each do |line|
  m, xr, ns, kind, val = line.split('|', 5)
  n = ns.to_i64
  if m == "round"
    # not what the round arm emits at HEAD (sp_flt_dec) -- print the row back
    puts line
    next
  end
  x = xr.to_f64
  begin
    y = model(m, x, n)
    # the emitter appends `.to_i` for a literal ndigits <= 0 (Int32)
    if n <= 0
      yi = y.to_i
      puts "#{m}|#{xr}|#{ns}|I|#{yi}"
    else
      puts "#{m}|#{xr}|#{ns}|F|#{fbits(y)}"
    end
  rescue ex
    puts "#{m}|#{xr}|#{ns}|E|#{ex.class.name}"
  end
end
