# Static Proc introspection (`arity` / `lambda?` / `parameters.inspect`)

Iteration 20 of the 2026-12-02 run. Target `test/proc_introspection.rb` (sole
obstacle, `REFUSED` at `method 'lambda' is not in the Crystal subset`).

## Hypothesis

A proc/lambda literal bound to a local whose every read is `arity`, `lambda?`
or `parameters.inspect` is never CALLED, so Ruby's answers are compile-time
facts and no Crystal Proc value has to exist: the literal can emit `nil` and
each read can fold. If that holds, the two-line `p.arity` / `l.arity` shape
converts `REFUSED`→`PASS` without any representation work.

## Commands

```sh
ruby --enable-frozen-string-literal test/proc_introspection.rb
SPINEL_CRYSTAL_WHYS=1 bin/spinel --target crystal test/proc_introspection.rb -S
bin/spinel --target crystal test/proc_introspection.rb -S > p.cr
crystal build --release -o p.bin p.cr && ./p.bin | diff -u <(ruby test/proc_introspection.rb) -
```

## Result

CRuby 4.0.9 answers:

```
2            false   [[:opt, :a], [:opt, :b]]
2            true    [[:req, :a], [:req, :b]]
```

`proc{}.parameters` / `lambda{}.parameters` are `[]` (not `[[]]`), so a
zero-parameter literal folds too. The emitted program is now

```
p = nil
puts(2_i64)
puts(false)
puts("[[:opt, :a], [:opt, :b]]")
l = nil
puts(2_i64)
puts(true)
puts("[[:req, :a], [:req, :b]]")
```

and `diff` is empty.

## Shape gates (all measured)

- plain required-parameter list only (`|a, b|`, empty). A rest / optional /
  post / keyword / block parameter keeps the refusal: `test/block_param_written_bp_suffix.rb`
  and `test/block_keyword_binding_gaps.rb` stay `REFUSED` at their own earlier
  seams, and a probe of `proc { |a, *b| }.arity` is still refused.
- `parameters` is only claimed when its own parent is a zero-argument
  `inspect`/`to_s`: the parameters value is an Array of 2-element Arrays of
  Symbols, and Crystal's `[{:opt, :a}]` rendering is not Ruby's, so folding the
  PAIR into the exact String both answer is the only faithful spelling.
  `p pr.parameters` (a bare print of the Array) therefore keeps the refusal.
- a `.call` site anywhere keeps the old path (`pr.arity` beside `pr.call(1,2)`
  is still refused, probed).
- a program that reopens `class Proc` keeps the refusal.

Closure reads are folded: `2.times { puts pr.arity }` and
`p pr.parameters.inspect` from inside a block are byte-identical to CRuby.

Measured over the whole corpus: the emission-manifest delta is exactly ONE
program, `test_proc_introspection`, and a 6-program subset (`proc_introspection`,
the three other proc-introspection tests, `issue_3097`, the iteration-19
canary) reports PASS / PASS / REFUSED / REFUSED / REFUSED / REFUSED — one gain,
no regression. `scripts/crystal_corpus.sh` was used, not the full corpus.

## Not landed (measured, parked)

The second slice the handoff named — `Symbol#to_proc` on a literal symbol
(`<sym>.to_proc.call(a, *rest)` → `a.<sym>(*rest)` and `<sym>.to_proc.arity`)
— is a separate rung; `test/issue_3097.rb` is still `REFUSED` and is the next
item in `STATE.md`.
