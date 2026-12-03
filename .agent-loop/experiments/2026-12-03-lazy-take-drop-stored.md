# Lazy `take`/`drop` stages, array-typed sources, and a Lazy held in a local

Iteration n226 (2026-12-03). Follows n225 (`2026-12-03-lazy-take-iterator.md`).

## Hypothesis

1. `a.lazy.take(n).to_a` / `a.lazy.drop(n).to_a` over an Array PARAMETER
   (`test_lazy_blockless_take_drop`) only needs `take`/`drop` as blockless lazy
   stages plus an array-typed source in `cr_lazy_source`; `drop` needs the
   `drop` -> `skip` name translation (the allowlist refused the name).
2. A Lazy chain HELD IN A LOCAL (`z = src.lazy...`) whose every read is a
   materializing force can be emitted as the eager source: the value never
   escapes, so `z.first`, `z.map { }.to_a`, `z.select { }.first(n)` are the
   same calls on the source. This is the analyzer's `lazy_alias_chain` shape
   (#2932/#3012), which the C backend fuses into a loop.
3. `take_while` is the one missing Iterator/Enumerable stage in that family
   (`enumerator_lazy`, `lazy_endless_take_while`).

## Probe

```
$ crystal run t3.cr   # Crystal 1.21
p (1..100).each.select { |x| x.even? }.skip(2).first(3).to_a  # [6, 8, 10]
p (1..).each.skip(2).first(2).to_a                            # [3, 4]
p (1..10).take_while { |x| x < 5 }                            # [1, 2, 3, 4]
p (1..).each.take_while { |x| x < 5 }.to_a                    # [1, 2, 3, 4]
```

Ruby: `[1,2,3,4].drop(1)` == `[2,3,4]`, `drop(-1)` raises ArgumentError, and
`drop(10)` on four elements is `[]`; Crystal's `skip(n)` agrees on all three
(negative raises too), and `Range#skip` answers the same Array.

## Measurement (before -> after, corpus harness)

* 65-program `.lazy` subset: 15 -> 20 PASS, 0 regressions, 0 new DIFF.
  Gains: `enumerator_lazy`, `issue_2932`, `issue_3012`,
  `lazy_blockless_take_drop`, `lazy_endless_take_while`.
* 779-program first/last/take/drop family (the n225 measurement set):
  128 -> 133 PASS, 0 regressions, 0 new DIFF (the same five).
* 154-program `.take(`/`.drop(` grep set vs the baseline: only the two
  expected REFUSED -> PASS rows, no PASS -> anything.

## 3. reverted / rejected

* `take`/`drop` as a lazy stage is REQUIRED only for `drop`; the analyzer
  already lowers `take` to `first`.
* A direct `.lazy.to_a` over an aliased source stays refused: the stored-lazy
  walk passes `fresh_src = 0` so a hop-0 `to_a`/`entries` read refuses (Ruby
  answers a fresh Array there, and the emitted local is the one object).
* `lazy_method_block_local`, `lazy_crosses_variable_and_method` still refuse:
  they need a METHOD whose tail is a Lazy value, and a local written INSIDE a
  lazy block. `lazy_to_a_beside_user_to_a` needs `force` plus a stored chain
  written from another stored chain's read; parked.
