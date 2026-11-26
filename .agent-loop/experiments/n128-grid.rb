# n128 CRuby oracle grid: Float#ceil/floor/truncate/round with ndigits.
# Prints "method|repr(x)|n|repr(answer)|class" for comparison with Crystal.
X = [0.0, -0.0, 0.5, -0.5, 1.005, -1.005, 2.5, -2.5, 0.3, -0.3,
     1.0 / 3, -1.0 / 3, 1.2345, -1.2345, 123.456, -123.456, 2.675,
     1.0000000000000002, 0.9999999999999999, 1e15, -1e15, 1e17, 1.5e300,
     -1.5e300, 1e-300, 1234567890.123456, -1234567890.123456]
N = [-400, -20, -5, -2, -1, 0, 1, 2, 3, 5, 10, 17, 18, 20, 40, 308, 309, 400]
M = %w[round ceil floor truncate]
X.each do |x|
  N.each do |n|
    M.each do |m|
      begin
        v = x.public_send(m, n)
        puts "#{m}|#{x.inspect}|#{n}|#{v.inspect}|#{v.class}"
      rescue => e
        puts "#{m}|#{x.inspect}|#{n}|RAISE #{e.class}"
      end
    end
  end
end
