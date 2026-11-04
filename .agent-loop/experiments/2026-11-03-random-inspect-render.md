# 2026-11-03 (17) — `Random#inspect`/`#to_s` render Ruby's `#<Random:0x...>` (1 DIFF→PASS)

## The row

`test_random_inspect` asked four things of a `Random`:

```
p(Random.new(5).inspect.start_with?("#<Random:0x"))   CRuby true
p(r.inspect.start_with?("#<Random:0x"))               CRuby true
p(r.to_s.start_with?("#<Random:0x"))                  CRuby true
p r.inspect.length                                    CRuby 28
```

Crystal renders its own type: `#<Random::PCG32:0x... @state=…, @inc=1>` (66
characters), so all three starts_with? answers were false and the program stopped.

## Measurement

Crystal 1.21 types `Random.new` (seeded and unseeded) as `Random::PCG32`, and
`Random` is a MODULE — `class Random` does not reopen ("Random is not a class,
it's a module"), while `class Random::PCG32` does. Reopening that class with
`inspect`/`to_s` writing `#<Random:0x` + a 16-digit hex object id + `>` gives a
28-character string, keeps `rand` working, and matches CRuby's shape (the
address itself is not compared).

## Change

A pre-pass sets `uses_random_inspect` when the program names the `Random`
constant; the prelude then reopens `Random::PCG32` with Ruby's `inspect`/`to_s`.
A program without `Random` pays nothing.

## Result

`test_random_inspect` is byte-identical to CRuby. Manifest delta is three
programs; all re-run: the target **DIFF→PASS**, `test_random_float_seed` stays
DIFF (its own numeric model), `test_box_random_argf` stays BUILDFAIL. 0
regressions.

Counts at HEAD: PASS **1,518** expected, DIFF 56, BUILDFAIL 308. Owed at the next
adoption: REMOVE the `test_exception_backtrace_empty` and `test_random_inspect`
rows, ADD the `test_nil_narrowing_flag_window` row carried from 584.

## Also measured this turn (no source change)

The `value_leaves_logic` widening gap was attempted in the analyzer and REVERTED:
`widen_arg_array` stops at a block parameter, and the fix (follow the block
binding with `bp_ix_first` and widen the receiver's elements) compiled but did
not change the program — the direct-store path never reaches it for this shape,
so the widening belongs to the boxed path or to the emitter's pin flow. Recorded
here so the next attempt starts from the measurement rather than the guess.
