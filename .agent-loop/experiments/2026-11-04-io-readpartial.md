# `IO#readpartial` with Ruby's order of checks

Iteration 645 (2026-11-04), M3 item: the BUILDFAIL row
`io_readpartial_negative_length`.

## Hypothesis

Crystal's `IO` has no `readpartial` at all. Ruby's `readpartial(n)` checks a
negative length FIRST (before reading or checking the stream — even a closed
handle says the same), answers "" for 0, and otherwise returns the available
bytes up to n (EOFError at EOF).

## Commands and probes

```
bin/spinel --target crystal test/io_readpartial_negative_length.rb -S > p.cr
crystal build --release -o p.bin p.cr; ./p.bin > got.out
ruby test/io_readpartial_negative_length.rb > ref.out; diff -u ref.out got.out
```

Ruby's answers: "", then ArgumentError "negative length -1 given", -3, -2
(through an `IO | Integer` value that is the IO at run time), "ab", then the
closed-handle negative-length ArgumentError.

## Change

`readpartial` on an IO/poly receiver routes through a gated registry:

```
def sp_readpartial(io : IO, n : Int) : String
  raise ArgumentError.new("negative length #{n} given") if n < 0
  return "" if n == 0
  buf = Bytes.new(n.to_i32)
  got = io.read(buf)
  raise IO::EOFError.new("end of file reached") if got == 0
  String.new(buf[0, got])
end
def sp_readpartial(x, n : Int) : String
  raise NoMethodError.new("undefined method 'readpartial' for an instance of #{x.class}")
end
```

Crystal spells EOFError `IO::EOFError`; the empty string and the
negative-length check are Ruby's, in Ruby's order.

## Result

The target is byte-identical to CRuby. Manifest delta is exactly that program
(HASH-only); the one-program corpus run is PASS (was BUILDFAIL), **0
regressions**. Gate green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2).
Expected at HEAD **PASS 1,555 / DIFF 37 / BUILDFAIL 290**.
