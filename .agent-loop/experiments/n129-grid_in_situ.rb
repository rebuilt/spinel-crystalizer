def try(l)
  r = yield
  puts "#{l} => #{r.inspect}"
rescue => e
  puts "#{l} !! #{e.class}: #{e.message}"
end
try("sqrt(-2)") { Math.sqrt(-2) }
try("sqrt(-1.5)") { Math.sqrt(-1.5) }
try("sqrt(-0.0)") { Math.sqrt(-0.0) }
try("sqrt(0.0)") { Math.sqrt(0.0) }
try("sqrt(2)") { Math.sqrt(2) }
try("sqrt(-x)") { x = 2; Math.sqrt(-x) }
try("sqrt(n)") { n = -3; Math.sqrt(n) }
try("log(0)") { Math.log(0) }
try("log(-1)") { Math.log(-1) }
try("log(2)") { Math.log(2) }
try("log2(0.0)") { Math.log2(0.0) }
try("log2(-1)") { Math.log2(-1) }
try("log10(0.0)") { Math.log10(0.0) }
try("log10(-2.5)") { Math.log10(-2.5) }
try("log1p(-1)") { Math.log1p(-1) }
try("log1p(-2)") { Math.log1p(-2) }
try("log1p(0)") { Math.log1p(0) }
try("acosh(1)") { Math.acosh(1) }
try("acosh(0.99999)") { Math.acosh(0.99999) }
try("acosh(2)") { Math.acosh(2) }
try("asin(1)") { Math.asin(1) }
try("asin(2)") { Math.asin(2) }
try("asin(-1.0000001)") { Math.asin(-1.0000001) }
try("acos(1.0)") { Math.acos(1.0) }
try("acos(2.0)") { Math.acos(2.0) }
try("acos(-1.0)") { Math.acos(-1.0) }
try("atanh(1)") { Math.atanh(1) }
try("atanh(0.5)") { Math.atanh(0.5) }
try("atanh(-2.0)") { Math.atanh(-2.0) }
try("gamma(0)") { Math.gamma(0) }
try("gamma(1)") { Math.gamma(1) }
try("gamma(-1)") { Math.gamma(-1) }
try("gamma(-0.5)") { Math.gamma(-0.5) }
try("gamma(-2.5)") { Math.gamma(-2.5) }
try("lgamma(-1)") { Math.lgamma(-1) }
try("lgamma(-0.0)") { Math.lgamma(-0.0) }
try("lgamma(3)") { Math.lgamma(3) }
try("exp(1)") { Math.exp(1) }
try("cbrt(-8)") { Math.cbrt(-8) }
try("sin(0)") { Math.sin(0) }
try("atan2(1,2)") { Math.atan2(1, 2) }
try("sqrt(s)") { Math.sqrt("x") }
try("log(s)") { Math.log(nil) }
try("sqrt(f)") { Math.sqrt(1.0 / 0) }
x = -4
try("local Math.sqrt(x)") { Math.sqrt(x) }
try("local sqrt(x)") { sqrt(x) }
include Math
try("bare sqrt(-4)") { sqrt(-4) }
try("bare asin(2)") { asin(2) }
try("bare log(0)") { log(0) }
try("bare gamma(-1)") { gamma(-1) }
