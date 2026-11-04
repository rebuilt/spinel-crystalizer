# Array#dig has Ruby's answers

Iteration 624 (2026-11-04), M3 item: the DIFF row `test_issue_2983` (family
`error-class-diverge`), plus two BUILDFAIL rows the same shape repaired.

## Hypothesis

Ruby's `Array#dig` answers nil when a step is missing or the value being dug
into is nil, and raises **TypeError** when an intermediate value has no `#dig`
at all (`2.dig(3)`); a non-Integer Array index raises the conversion TypeError.
Crystal's `Array#dig` raises **IndexError** for the nil/missing cases, so the
program's `rescue => e; e.class` printed `IndexError` instead of `TypeError`,
and the nil-step lines aborted the program.

## Commands and probes

```
bin/spinel --target crystal test/issue_2983.rb -S > p.cr
crystal build --release -o p.bin p.cr; ./p.bin > got.out
ruby test/issue_2983.rb > ref.out; diff -u ref.out got.out
```

The five `dig` lines: `[1,[2]].dig(1,0,3)` → TypeError,
`[1,[2]].dig(1,0)` → 2, `[1,[2,[3]]].dig(1,1,0)` → 3,
`[[nil]].dig(0,0,5)` → nil, `[{a:7}].dig(0,:a)` → 7. A standalone Crystal
probe of the helper below reproduced all five.

## Change

An Array/poly receiver's `dig` routes through a gated `sp_dig`:

```
def sp_dig(x, k)              # one step: nil value -> nil; Array needs an Int
  ... x.is_a?(Array) -> x[k]? with a TypeError for a non-Int key
  ... x.is_a?(Hash)  -> x[k]?
  ... else TypeError "X does not have #dig method"
end
def sp_dig(x, k, *rest)       # nil step answers nil; otherwise recurse
  v = sp_dig(x, k); return nil if v.nil?; sp_dig(v, *rest)
end
```

A Hash receiver keeps its own path (Crystal's `Hash#dig` has no Array arm); the
user-method check defers a program's own `dig`. The helper emits `class
TypeError` only when the program does not already get it from the add/str-plus
helpers.

## Result

`test_issue_2983` is byte-identical to CRuby. Manifest delta is 3 programs; the
targeted 3-program run gives the target **DIFF→PASS**,
`test_yield_receiver_builtin_dig` and
`test_yield_receiver_builtin_hash_pair_enumerable` **BUILDFAIL→PASS**; the
other two keep PASS, **0 regressions**. Gate green (`JOBS=12`; ledger
agree=107 refuse=19 diverge=2). Expected at HEAD **PASS 1,541 / DIFF 37 /
BUILDFAIL 303**.

## Measured and reverted on the way

- `test_poly_recv_hash_dup`: the crash was a MatchData misdispatch — the
  `cr_expr_may_matchdata` heuristic treated any call named `match` as
  `Regexp#match`, including the program's own `Router.match`, so a following
  `m[:key]` went through `sp_matchdata_get`. Excluding a user class/module
  constant receiver fixed the run-time misdispatch but left the program at a
  build error (the poly-hash `.dup` dispatch is a separate gap), i.e. no status
  gain; reverted.
- `test_yield_receiver_builtin_itself_hash_and_case_methods`: the Symbol
  case-mapping asks for `:ab.capitalize` → `:Ab`. Crystal 1.21 cannot build a
  Symbol from a runtime String (`String#to_sym`/`Symbol.new` do not exist), so
  the helper cannot answer it; reverted.
