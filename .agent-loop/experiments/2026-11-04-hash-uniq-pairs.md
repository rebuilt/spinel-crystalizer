# `Hash#uniq` on a poly receiver answers its pairs

Iteration 625 (2026-11-04), M3 item: the BUILDFAIL row
`test_yield_receiver_builtin_hash_pair_enumerable` (the leftover of iteration
624's `dig` family).

## Hypothesis

A method whose `yield` has a Hash site beside an Array site is emitted once and
monomorphized per call site. The `uniq` arm routes a poly receiver through
`sp_uniq_eql`, which only accepted an Array, so the Hash instantiation failed
to build ("expected argument #1 to 'sp_uniq_eql' to be Array(T), not
Hash(Symbol, Int64)"). Ruby's `Hash#uniq` enumerates `[key, value]` pairs, so
the helper needs a Hash overload that materializes the pairs.

## Commands and probes

```
bin/spinel --target crystal test/yield_receiver_builtin_hash_pair_enumerable.rb -S > p.cr
crystal build --release -o p.bin p.cr
```

Before: build error at `sp_uniq_eql(yield)` for the Hash instantiation. Ruby's
answer for the site is `[[:a, 1], [:b, 2]]` (probed).

## Change

A gated Hash overload beside the Array one:

```
def sp_uniq_eql(a : Hash) : Array
  sp_uniq_eql(a.to_a.map { |pair| [pair[0], pair[1]] })
end
```

The pair Arrays keep Ruby's shape (`[k, v]`, not Crystal's `{k, v}` Tuple) and
the Array helper keeps the eql? dedupe rule.

## Result

The target is byte-identical to CRuby. Manifest delta is 6 programs (the helper
text is shared by every `sp_uniq_eql` user); the targeted 6-program run keeps
its 3 PASSes and the other BUILDFAIL, and moves the target
**BUILDFAIL→PASS**, **0 regressions**. Gate green (`JOBS=12`; ledger agree=107
refuse=19 diverge=2). Expected at HEAD **PASS 1,542 / DIFF 37 / BUILDFAIL 302**.
