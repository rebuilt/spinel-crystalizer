# 2026-12-03 — a finite Range as an eager `.lazy` source

## Question

`Enumerator::Lazy` has no Crystal counterpart, but the emitter already claims a
`lazy` chain whose every consumer materializes (it emits the receiver and lets
the verified Array forms run). That model only accepts an Array/Hash literal (or
a single-write local bound to one) as the SOURCE; a Range source keeps the
"method 'lazy' is not available on this receiver" refusal. The 2026-12-03
re-survey (`scripts/crystal_obstacle_survey.sh`: 2,246 sole-obstacle programs)
lists **19** programs whose only obstacle is that refusal.

A finite range has a terminating eager walk, so the eager spelling answers the
same values as Ruby's lazy/demanding pipeline whenever the whole chain
materializes. An endless range (`1..`, `1..Float::INFINITY`) must stay refused,
because materializing it would hang where Ruby's terminal answers a prefix.

## Command

```
# after the change below:
bash scripts/crystal_corpus.sh /tmp/lazy65.txt /tmp/lazy65c 8
# /tmp/lazy65.txt is every test program mentioning `.lazy` (65 programs)
```

The change: `cr_lazy_source` accepts

- a finite Range node: both ends present, neither end a literal
  `Float::INFINITY` (through its negation) — `cr_lazy_finite_range`;
- a zero-argument top-level method whose WHOLE body is one finite Range
  (`def src; (1..9); end`) — `cr_lazy_call_range_tail`, with the same
  single-definition/top-level/parameter-less guards `cr_proc_method_tail_lit`
  uses;
- parentheses around either.

A Range is immutable, so the eager `.to_a` it spells is always a fresh Array;
the arm therefore answers `fresh = 2` (the Array literal's aliasing
distinction does not apply).

## Result

Over the 65 `.lazy`-mentioning programs, against `test/crystal_corpus_baseline.txt`:

```
REFUSED -> PASS      test_lazy_nested_chain      (array literals + (1..3)/(1..x) finite ranges)
REFUSED -> PASS      test_lazy_range_local       (r = (1..9); r.lazy.map{}.first(3))
REFUSED -> PASS      test_lazy_range_method      (def src; (1..9); end; src.lazy...)
REFUSED -> BUILDFAIL test_int_min_range_iteration (its lazy line is finite, but the
                                                  program ALSO has `(m..).each.first`,
                                                  whose analyzer lowering is
                                                  `take(1)[0]?` and Crystal's
                                                  Range::ItemIterator has no `take`)
```

5 baselined PASSes in the set held; no PASS regression, no new DIFF.

A second measured variant added `drop_while` and `each_slice`/`each_cons` to
the lazy consumer table: it turned `test_lazy_drop_while_each_slice` into
REFUSED→BUILDFAIL as well (the direct `drop_while` call is not renamed to
Crystal's `skip_while` outside the `__enum_` passthrough), gained nothing, and
was reverted. Probed Crystal 1.21 forms for the next attempt:
`(1..10).skip_while { |x| x < 3 }.to_a` and
`Array#each_slice(2).to_a` agree with CRuby, so that program needs the direct
rename, not a different model.

## Conclusion

A finite Range (and a method whose whole body is one) is a sound eager source
for the existing lazy model. Landed with 3 PASS gains. The one exposure is a
pre-existing, unrelated emitter gap (`take` on a blockless-`each` Iterator,
produced by the analyzer's bare-`first` lowering) — it is the next item, not a
consequence of the lazy spelling.
