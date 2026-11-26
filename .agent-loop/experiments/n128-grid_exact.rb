# n128 CRuby oracle, exact-bit form.  Float answers print as the 16 hex digits
# of the IEEE-754 big-endian bit pattern (so -0.0 vs 0.0 is captured and no
# rendering difference can lie); Integer answers print their digits.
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
        if v.is_a?(Float)
          puts "#{m}|#{x.inspect}|#{n}|F|#{[v].pack('G').unpack1('H*')}"
        else
          puts "#{m}|#{x.inspect}|#{n}|I|#{v}"
        end
      rescue => e
        puts "#{m}|#{x.inspect}|#{n}|E|#{e.class}"
      end
    end
  end
end
