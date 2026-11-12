# `count(x)` on a union/boxed receiver and on a definite Hash

Iteration 928 (item `test/boxed_count_value`, a BUILDFAIL singleton named by the
iteration-926 survey).

## What the emitted program does

`test/boxed_count_value.rb` reads values out of mixed literals and calls
`count(x)` on them:

```
h = [{ a: 1, b: 2 }, 0][0]      # cast to Hash(Symbol, Int64)
r = [(1..10), 0][0]             # same
e = [[1, 2, 2, 3].each, 0][0]   # ItemIterator(...) | Int64  -- NOT cast
a = [[1, 1, 2], 0][0]           # Array(Int64) | Int64      -- NOT cast
```

The two element reads that are call receivers but whose element is an iterator
(or a plain array) stay an `Iterator | Int64` / `Array | Int64` union, where the
argument `2` also matches the `Int64` member: Crystal has no `count` there.

`crystal build` stops at `e.count(2_i64)`:
`undefined method 'count' for Int64 (compile-time type is
(Indexable::ItemIterator(Array(Int64), Int64) | Int64))`.

## The second, latent divergence

Crystal *does* compile `Hash#count(obj)` but compares against the yielded
`Tuple(Symbol, Int64)`, so `{a: 1, b: 2}.count([:a, 1])` answers **0** where
CRuby counts its `[key, value]` **pairs** and answers 1. Probed:

```
p({:a => 1, :b => 2}.count([:a, 1]))   # Crystal 0, CRuby 1
p([1,2,2,3].each.count(2))             # Crystal 2, CRuby 2 (Iterator#count ok)
p((1..10).count(3))                    # Crystal 1, CRuby 1
p("hello".count("l"))                  # Crystal 2, CRuby 2 (char-set, same)
```

So a definite Hash receiver with an ARRAY argument must be claimed as well.

## Hand-patched measurement

`/tmp/exp/boxed_count/prog2.cr` = the emitted program with `sp_count_x_any`
inserted and every call site routed through it:

```crystal
def sp_count_x_any(x : Hash, v) : SpValue
  n = 0_i64
  x.each { |(k, val)| n += 1 if [k, val] == v }
  sp_box(n)
end
def sp_count_x_any(x : Array, v) : SpValue   # x.count(v)
def sp_count_x_any(x : Range, v) : SpValue   # x.count(v)
def sp_count_x_any(x : String, v) : SpValue  # x.count(v)
def sp_count_x_any(x : Iterator, v) : SpValue
  n = 0_i64
  x.each { |e| n += 1 if sp_count_elem(e, v) }   # sp_count_elem(Tuple) -> e.to_a == v
  sp_box(n)
end
def sp_count_x_any(x : Int, v) : SpValue     # Ruby's NoMethodError
```

Result: byte-identical to CRuby (`[1, 0, 0] [1, 0] 1 2 1 2 2`). Two details the
patch measured:

- the Hash-each iterator yields `Tuple(Symbol, Int64)`, so a plain
  `x.count(v)` answers 0 for a Ruby pair Array; the Tuple arm rebuilds the pair
  Array (`e.to_a == v`), which is what makes line 5 answer 1;
- the helpers need the gated `class NoMethodError` declaration (the prelude
  emits it only when `uses_no_method_error` is set).

## Decision

Land a gated `sp_count_x_any` with one arm per kind (Crystal resolves a union
argument member by member, and a generic fallback would re-type-check the body
against every member — the same reason `sp_count0` spells one arm per kind), and
claim the call at exactly one site: a union/poly/unknown receiver with one
argument (the same receiver predicate as `sp_count0`). A definite Hash receiver
is NOT claimed here: the existing `sp_hash_count` arm already answers Ruby's
pair count, and a first measured version that claimed Hash receivers preempted
it and re-emitted `test_count_uses_equality`.

The call-site gate also needs `!cr_any_method_named(g, "count")`: a first
version that only consulted `cr_user_method_ok` claimed two baselined PASSes
that define their own `count` on a poly receiver
(`test_share_strings_builtin_fallback_arguments`,
`test_symbol_reopen_string_names` — the latter a reopened `class Symbol`), since
the receiver class of a union is not known statically. The 315-program
`.count`/`count`-named subset caught both.

The arms return `Int64` (Ruby's count is always an Integer); the scalar kinds
with no `count` raise Ruby's `NoMethodError`, and a user class that defines
`count` answers through its own method.
