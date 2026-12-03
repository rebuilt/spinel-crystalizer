# Random#rand on a Float range (2026-12-02, iteration 11)

Target: `test/random_empty_float_range` (BUILDFAIL at HEAD).

## Hypothesis

`r.rand(<range>)` is emitted as a plain Crystal call. Crystal's
`Random#rand` only takes a HOMOGENEOUS `Range(Float, Float)` /
`Range(Int, Int)`, so a mixed literal range (`3.5..1`, `3..1.5`,
`2...2.0`) is a build error. Even once it builds, Ruby's rule is:

1. an empty range (`begin > end`, or `begin == end` with an exclusive
   end) raises `ArgumentError: invalid argument - <range.inspect>` BEFORE
   the draw (so the generator is not advanced), and
2. a non-empty float range draws `begin + (end - begin) * rand` and answers
   a Float, with `begin == end` (inclusive) answering `begin`.

## Experiment

Hand-patched `/tmp/exp/randf/prog2.cr` from the emitted program with four
numeric overloads of `sp_rand_range` (Float/Float, Int/Float, Float/Int and
a defensive Int/Int arm delegating to Crystal's native draw) plus one core
that performs Ruby's empty check before drawing and returns `begin` when
the bounds are equal.

```
crystal build --release -o prog2.bin prog2.cr    # rc=0
./prog2.bin | diff -u test/random_empty_float_range.rb.expected -
# BYTE-IDENTICAL (all 21 lines)
```

The parameter shape (`def roll(range); Random.new(5).rand(range); end`)
works because the emitted parameter is unannotated and Crystal
monomorphizes it to `Range(Float64, Float64)` at every call site, so the
helper's overload resolves per instantiation.

## Measured detail (recorded, not needed for the target)

CRuby's INCLUSIVE float draw is not `begin + (end - begin) * t` with the
same `t` an exclusive draw uses (probed over five seeds and five ranges:
the exclusive case is exactly `begin + (end-begin)*t` where
`t = Random.new(s).rand`, the inclusive case differs by ~1e-9 relative and
in both directions, so it is a different quantisation of the same stream;
`(vin-b)/(vex-b)` is seed-dependent). This backend already generates
Crystal's PCG32 sequence rather than CRuby's MT19937, so no seeded program
prints raw draws; the corpus checks membership and class only, which the
simple scaling satisfies. The exclusive/inclusive membership tests
(`<= end` / `< end`) both hold for `t in [0,1)`.

## Conclusion

Implement the four-overload helper gated on a `TY_RANDOM` receiver and a
provably Float-involving numeric range argument, so no int-range program
changes shape.
