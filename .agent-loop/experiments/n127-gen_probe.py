import sys

VALS = ["0.5", "2.5", "-2.5", "1.005", "-1.005", "1.015", "0.145", "8.885",
        "0.5005", "1.0005", "0.05", "0.25", "1.25", "5.0", "25.0", "2500.0",
        "-2500.0", "2.675", "-2.675", "1.5", "-0.5", "0.125", "0.375", "9.99",
        "99.99", "1.0e30", "-1.0e30", "1.0e-10", "-1.0e-10",
        "0.30000000000000004", "1234567890123456.0", "0.0", "-0.0", "3.0",
        "0.49999", "0.50001", "123.456789", "-123.456789", "1e16", "0.1",
        "-9.995", "9.995", "0.9999999999", "12345.6789", "1e-300", "1e308",
        "0.000125", "9999999.0"]
NDS = [3, 2, 1, 0, -1, -3, -20, 17, 20]

def e(v):
    return "(%s)" % v if v.startswith("-") else v

HELPER = open("/tmp/exp/n127/helper.cr").read()

rb = []
cr = [HELPER]
for v in VALS:
    for n in NDS:
        # CRuby's Float#round answers an Integer for ndigits <= 0, and the
        # emitter appends .to_i there, so the probe compares the same shape.
        rb.append('puts "R %s %d #{(%s.round(%d)).to_f}"' % (v, n, e(v), n))
        call = "sp_flt_dec(%s, %d)" % (e(v), n)
        # The emitter appends .to_i for ndigits <= 0; a magnitude past Int64 is
        # not representable there in either language, so those rows compare the
        # rounded value itself.
        big = abs(float(v)) >= 9.0e18
        cr.append('puts "R %s %d #{%s}"' % (v, n, call if (n > 0 or big) else call + ".to_i64.to_f"))
open("/tmp/exp/n127/probe.rb", "w").write("\n".join(rb) + "\n")
open("/tmp/exp/n127/probe.cr", "w").write("\n".join(cr) + "\n")
sys.stderr.write("probe lines: %d\n" % len(rb))
