# `sum` on a poly/union receiver starts at Integer 0

Iteration 631 (2026-11-04), M3 item: the BUILDFAIL row
`boxed_float_array_empty_sum` (a boxed Float array's empty sum).

## Hypothesis

CRuby's `Enumerable#sum` starts its accumulator at Integer 0 and only a Float
element promotes it, so an EMPTY Float array answers `0` (Integer). Crystal's
`Array#sum` answers `0.0`. A union receiver (`box[0]` with Arrays and a scalar)
also has no single Crystal `sum` to call, so the program did not build
("undefined method 'sum' for Int64 (Array(Float64) | Int64)").

## Commands and probes

```
bin/spinel --target crystal test/boxed_float_array_empty_sum.rb -S > p.cr
crystal build --release -o p.bin p.cr
```

Probed Crystal: `[1.5].select { false }.sum` is `0.0`, while `.sum(0.0)` is
`0.0` and `.sum(0)` is `0` — so only the NO-SEED empty case needs the Integer
answer.

## Change

A poly/union receiver's `sum` (zero or one argument) routes through a gated
`sp_sum_any`:

```
def sp_sum_any(x : Array)          # no seed: Ruby's Integer 0 on empty
  x.empty? ? 0 : x.sum
end
def sp_sum_any(x : Array, seed)
  x.sum(seed)
end
def sp_sum_any(x, *args)           # a non-Array union arm: Ruby's NoMethodError
  raise NoMethodError.new("undefined method 'sum' for an instance of #{x.class}")
end
```

(`class NoMethodError` is now also emitted for `uses_sum_any`.) A concrete
Array receiver keeps its existing path.

## Result

The target is byte-identical to CRuby. Manifest delta is 13 programs; the
targeted 13-program run keeps its 12 PASSes and moves the target
**BUILDFAIL→PASS**, **0 regressions**. Gate green (`JOBS=12`; ledger
agree=107 refuse=19 diverge=2). Expected at HEAD **PASS 1,546 / DIFF 37 /
BUILDFAIL 298**.
