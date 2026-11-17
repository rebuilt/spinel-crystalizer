# `Range#cover?` with an argument Crystal's `covers?` cannot type

Item: the union-ARGUMENT slice of the emitted-union item —
`test_range_cover_boxed_range_arg` (and its sibling
`test_range_cover_boxed_other_class`), both of which failed to build with
`undefined method '>=' for Range(...)` inside Crystal's `Range#includes?`.

## Hypothesis

Crystal's `covers?` (`includes?`) compares the argument with the receiver's own
endpoints. An argument whose Crystal type is a Range, a container, or another
scalar kind therefore cannot be typed at all, while Ruby's `cover?` answers
`false` for a value it cannot compare and walks a Range argument's endpoints.

## The oracle rule (CRuby `range.c`)

`range_cover` dispatches on the argument being a Range:

* value: `r_cover_p` — `beg.nil? || r_less(beg, val) <= 0` and
  `end.nil? || r_less(val, end) <= -excl`, where `r_less` is
  `OPTIMIZED_CMP`, i.e. a `nil` comparison counts as "greater" (INT_MAX), never
  as a raise.
* range: `r_cover_range_p` — the empty-value check
  `r_less(vb, ve) > (vexcl ? -1 : 0)`, the begin test through `r_cover_p`, then
  `cmp_end` (`end <=> ve`, nil -> false), then
  `rexcl == vexcl ? cmp_end >= 0 : rexcl ? cmp_end > 0 : cmp_end >= 0 || end >= val.max`
  where `val.max` is the exclusive range's max (`Integer` end -> `end - 1`;
  any other end raises TypeError, rescued into false).

## Probes

    ruby -e 'p (1..3).cover?(2...4), (1..3).cover?(2...5), (1.0...3.0).cover?(2...4)'
    # => true, false, false
    ruby -e 'p (1...3).cover?(1..3), (1...3).cover?(1...3)'
    # => false, true
    ruby -e 'p (1..3).cover?(2.5), (1..3).cover?(:s), (1..3).cover?(nil)'
    # => true, false, false
    ruby test/range_cover_boxed_range_arg.rb
    # => [0, true] … [10, false], then the three endpoint blocks

The helper `sp_covers_any(r, x)` implements exactly that: `sp_cmp_may` (rescue
ArgumentError -> nil), `sp_cmp_less` (nil -> 1, Ruby's INT_MAX),
`sp_cover_value`, `sp_cover_range_arg`, and a runtime `case r when Range` whose
else arm raises Ruby's `NoMethodError` naming the receiver kind.

## Gate

`cr_cover_needs_any` claims the call when the receiver is poly/unknown, the
argument is a definite Range, or the argument's kind cannot be compared with a
definite receiver kind (a String/nil/container against a numeric Range, a
container/nil/Symbol against a String range). A definite numeric argument
against a definite range keeps Crystal's own `covers?` (and a String against a
String range).

## Measured result

52 programs mention `cover?`. Corpus harness over all of them
(`bash scripts/crystal_corpus.sh /tmp/cover52.txt /tmp/exp/cover52b 8`):

* `test_range_cover_boxed_range_arg` BUILDFAIL -> **PASS** (byte-identical)
* `test_range_cover_boxed_other_class` BUILDFAIL -> **PASS** (byte-identical)
* `test_range_cover_range_boxed` REFUSED -> **BUILDFAIL** exposure: its next
  seam is `Range#include?` with a Range argument (`x.include?(2..3)`), a
  different construct.
* no other transition; 0 PASS regressions, 0 new DIFF.

Manifest delta is exactly those three programs.

`test_issue_3064` (`a = ("a".."e")`, `p a.cover?(5)`) was measured with a
BROADER gate first: with the String-range arm accepting a definite Integer
argument the program BUILDS but then diverges on two unrelated rungs
(`("a".."e").size` is `nil` in Ruby and `5` here; `[*"a".."c"]` expands to
`["a","b","c"]` and here answers `[["a".."c"]]`). A hidden divergence is worse
than the loud build error, so the gate keeps a definite numeric argument
against a String range on the existing build-error path.

Counts at HEAD: PASS 2,035 / DIFF 32 / BUILDFAIL 107 / REFUSED 6,983.
