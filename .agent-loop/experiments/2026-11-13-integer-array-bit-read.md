# Integer#[] bit reads (iteration 14, 2026-11-13)

## Frontier measurement

`scripts/crystal_obstacle_survey.sh` over the 9,159-program list (24 jobs) and a
name-preserving re-aggregation of the refused programs of run
`20261113-000517` (2,180 sole-obstacle programs) puts the leading buckets at:

```
153  an instance variable with a poly/unknown type      (parked)
 95  String << (immutable receiver, mutable-string model)
 87  rescue NoMethodError                              (parked at 964)
 84  lambda/proc                                        (value model)
 72  pattern matching (`case ... in ...`)
 60  a side-effecting statement in a class/module body
 58  an integer that overflows 64 bits
 45  a keyword-argument hash in a positional position
 40  method 'proc' / 39 'method' / 31 'Rational'
 22  method 'class'
 21  respond_to? / 18 freeze / 15 frozen? / 5 send
```

Measured and rejected the same turn:

- `Hash#key? on a boxed value` (11 programs, the `hash_nil_key_*` family): the
  arm itself works and one program passes (`test_hash_empty_literal_alias_key`),
  but 8 of the 11 then run into `Index out of bounds` on an Array read past its
  end (`[5, 6][ARGV.size + 7]`) — the parked nil-extension element read — so the
  change turns 8 REFUSED programs into DIFFs (wrong answers) for 1 PASS.
  Reverted; the refusal is the honest state.

## The rung taken: Integer#[]

10 sole-obstacle programs, all refused by one arm (`Ruby's Integer#[] bit read
has no Crystal form`), and the C backend's spec is already implemented and
probed (`lib/spinel_rt.h: sp_int_bit`, `lib/sp_cold.c: sp_int_bit_range`,
`lib/sp_range.h: sp_range_bit_width`).

Probed against CRuby 4.0.9 (the corpus oracle, run without
`--enable-frozen-string-literal`):

```
5[0]=1 5[1]=0 6[1,2]=3 (2**70)[70]=1 -1[100]=1
255[0..3]=15 255[4..]=15 255[1,3]=7 255[5..2]=7 255[3..0]=?
255[..3] -> ArgumentError "The beginless range for Integer#[] results in infinity"
n[-1] (any negative index) = 0        # (n << -i) & 1
-big[n] for n >= 64 = sign bit        # -1[63]=1 -1[64]=1 255[64]=0
```

So `n[i]` is `(n >> i) & 1` in the infinite two's-complement view, `n[start,len]`
is `(n >> start) & ((1<<len)-1)` with a negative start shifting LEFT, and
`n[range]` is the same field with `last - start + 1` bits (the C helper's
`sp_range_bit_width`).

## Plan measured

Port the three C helpers to the Crystal prelude behind `uses_int_bit`, and claim
the emitter arm only when the receiver is `TY_INT` (a Bignum receiver stays
refused) and every index argument is an integer (or an integer-bound Range).
`(2**70)[70]` stays REFUSED: the arm no longer swallows the receiver, so the
TY_BIGINT node behind it is emitted and refused by name ("an integer that
overflows 64 bits") instead of silently building `2_i64 ** 70`.
