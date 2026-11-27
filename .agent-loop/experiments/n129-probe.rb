def try(label)
  r = yield
  puts "#{label} => #{r.inspect}"
rescue => e
  puts "#{label} !! #{e.class}: #{e.message}"
end

try("sqrt(-1)") { Math.sqrt(-1) }
try("sqrt(-1.0)") { Math.sqrt(-1.0) }
try("sqrt(0)") { Math.sqrt(0) }
try("log(0)") { Math.log(0) }
try("log(0.0)") { Math.log(0.0) }
try("log(-1)") { Math.log(-1) }
try("log(-1.5)") { Math.log(-1.5) }
try("log2(0.0)") { Math.log2(0.0) }
try("log2(-1)") { Math.log2(-1) }
try("log10(0.0)") { Math.log10(0.0) }
try("log10(-2.5)") { Math.log10(-2.5) }
try("asin(2)") { Math.asin(2) }
try("asin(-1.0000001)") { Math.asin(-1.0000001) }
try("acos(2.0)") { Math.acos(2.0) }
try("acos(-1.0)") { Math.acos(-1.0) }
try("atanh(1)") { Math.atanh(1) }
try("atanh(-2.0)") { Math.atanh(-2.0) }
try("gamma(0)") { Math.gamma(0) }
try("gamma(-1)") { Math.gamma(-1) }
try("gamma(-0.5)") { Math.gamma(-0.5) }
try("cbrt(-8)") { Math.cbrt(-8) }
try("lgamma(-1)") { Math.lgamma(-1) }
try("tan(1)") { Math.tan(1) }
try("hypot(3,4)") { Math.hypot(3, 4) }
