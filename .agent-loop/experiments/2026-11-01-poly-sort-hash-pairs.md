# `sort` on a poly receiver: Hash pairs

Date: 2026-11-01 (iteration 472). Frontier: the `undefined method 'sort' for
Hash` tail singleton (`test_yield_receiver_sort_reverse_site_kinds`).

## Question

```ruby
def t_sort = yield.sort
p t_sort { [3, 1, 2] }   # [1, 2, 3]
p t_sort { {a: 1} }      # [[:a, 1]]   <- Ruby's Hash#sort answers PAIRS
```

The receiver is a `yield`, so its kind is poly; the emitted `yield.sort()` has
no Hash form (Crystal's Hash has no `sort`). The existing Hash-pairs arm keys on
the receiver's analyzer type being a hash, which a poly site is not.

## Measurement

Ruby's `sort` on an Array sorts its elements; on a Hash it sorts `[key, value]`
pairs (a side-effect-free, new Array). Crystal's `Array#sort` needs a single
`<=>` for the element type, and a heterogeneous pair (`[:a, 1]`) has none — the
backend's `sp_cmp_any` is the Ruby comparator that raises ArgumentError for an
incomparable pair.

## Implementation

A gated `sp_sort_any` (`uses_sort_any`, which also sets `uses_cmp_any`):

```crystal
def sp_sort_any(x : Hash) : Array
  x.to_a.map { |kv| [kv[0], kv[1]] }.sort { |a, b| sp_cmp_any(a, b) }
end
def sp_sort_any(x : Array(T)) : Array(T) forall T
  x.sort
end
```

and an emitter arm for a zero-argument `sort` (no block) on a POLY/UNKNOWN
receiver (a user-defined `sort` keeps its path).

## Result

Manifest delta is 5 programs. The targeted run gives exactly one transition —
`test_yield_receiver_sort_reverse_site_kinds` BUILDFAIL→**PASS**, byte-identical
to CRuby on all four lines — and the four baselined PASSes
(`test_issue_2928`, `test_issue_2935`, `test_yield_receiver_builtin_shuffle`,
`test_yield_receiver_builtin_sort_still_hand_written`) hold. No new DIFF. Gate
green (inventory unchanged -- the row stays until the next full run -- ledger
agree=107 refuse=19 diverge=2).

Expected at HEAD: **PASS 1,405**, DIFF 93 (3 fixable), BUILDFAIL **314**,
REFUSED 7,345.
