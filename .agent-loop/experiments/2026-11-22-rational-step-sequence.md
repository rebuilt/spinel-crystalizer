# 2026-11-22 — Rational#step as a materialized sequence (phase n42)

## Item

`test/rational_step` is a BUILDFAIL at HEAD on `undefined method 'step' for
SpRational`. The handoff's shape: a bounded, EAGER materialization of the
sequence, so the existing Array machinery drives it, inside the
`uses_rational`-gated `SpRational` struct so the unconditional prelude (and the
other 2,309 emitted programs) does not move.

## Hypothesis

CRuby 4.0.9 answers `Numeric#step` on a Rational (n39's warning "Ruby removed
`Rational#step` long ago" is wrong for this oracle), and every blockless use in
the test is an immediate `.to_a`/`.map`, so an `Array(SpRational)` answers it.
A hand-patched emission, BUILT and RUN against CRuby, is the discriminator.

## CRuby probe (ruby 4.0.9, this machine)

| probe | answer |
| --- | --- |
| `Rational(1,2).step(10).to_a` | `(1/2), (3/2), … (19/2)` — start, +1, while `<=` |
| `r.step(2, Rational(1,3)).to_a` | `(1/2) (5/6)` — a Rational step |
| `r.step(1).to_a` | `[]` — the start alone when it is already past |
| `r.step(2).to_a.size` | `2` (the test's tenth value is `(19/2)`) |
| `r.step(2){} .equal?(r)` | `true` — a block answers the RECEIVER |
| `r.step(2, nil){} .equal?(r)` | `true` — a nil STEP is Ruby's default 1 |
| `r.step(1,0){}` | `ArgumentError: step can't be 0`, before the first yield |
| `Rational(5,2).step(1, -1).to_a` | `[(5/2), (3/2), (1/2)]` — the DIRECTION is the step's sign |
| `Rational(1,2).step(Rational(3,2), Rational(1,2)).to_a` | `[(1/2), (1/1), (3/2)]` — a Rational bound |
| `Rational(1,2).step(2.5).to_a` | `[0.5, 1.5, 2.5]` — a FLOAT bound answers FLOATS |
| `r.step(1)` with no limit | `Enumerator::ArithmeticSequence`, endless |
| `r.step(2)` blockless, printed | `(1/2.step((5/2), 1))` — NOT an Array |

The last two rows are the rung's honest edges: the emitted value is an
`Array(SpRational)`, so the blockless value's class and an endless walk are not
Ruby's. Both stay NAMED refusals (see below), and no corpus program prints a
bare blockless Rational step value.

## Discriminating run before touching C

Hand-patched the emitted `.cr` (a gated top-level
`sp_rat_step(recv, limit, by) : Array(SpRational)` using the struct's own
operators) and built + ran it:

```
bin/spinel --target crystal -S test/rational_step.rb > rs.cr 2>/dev/null
# + sp_rat_step, + sp_rat_i, call rewritten
crystal build --no-codegen rs.cr && crystal build --release -o rs.bin rs.cr
ruby test/rational_step.rb > ref.out; ./rs.bin > got.out; diff -u ref.out got.out   # empty
```

Then the same shape was probed in an isolated program (also byte-identical to
CRuby) for: the default step, `step(2, nil)`, `each_slice(3)` over the sequence,
a statement-position block, a value-position block answering the receiver, the
empty descending result, and the keyword form `step(to:, by:)` in BOTH written
orders (the analyzer canonicalizes the pair to `to` then `by`, which is exactly
the positional order the emitter reads).

## Landed shape

- `sp_rat_step(recv : SpRational, limit : SpRational, by : SpRational) : Array(SpRational)`
  in the `uses_rational`-gated prelude block (`uses_rat_step` flag): zero-step
  `ArgumentError` first, then `while by < 0 ? x >= lim : x <= lim`.
- `sp_rat_i(v : Int64) : SpRational` — every walk and bound is normalized to
  `SpRational`, which also keeps the emitter's own `recv` expression evaluated
  exactly once (the naive inline `__sx = <recv>; __sl = <limit>` form evaluates
  it twice, caught by the keyword-order probe).
- Three spellings at the call site: blockless answers the Array; a block in
  STATEMENT position is `sp_rat_step(…).each do |x| … end`; a block in VALUE
  position is `(__sprstN = recv; __sprstN.tap { |b| sp_rat_step(…).each do … end })`
  — Ruby answers the receiver, Crystal's `each` answers `Nil`.

## Named refusals (not placeholders)

- `an endless Rational#step (the sequence never ends, so it cannot be materialized)`
  — a missing or literal-nil limit.
- `a Rational#step with a FLOAT bound (Ruby answers Float values there, the emitted walk answers Rationals)`.
- `a Rational#step operand the emitted Rational cannot add (only an Integer or a Rational step walks the exact sequence)`.
- `a Rational#step block that can break (Ruby answers the break value out of the call)`.

## Manifest delta

`bash scripts/crystal_emission_manifest.sh generate`: exactly **one** row moves
(`test_rational_step`), totals unchanged at 9,159 programs / **2,329 emitted** /
6,830 refused. The `sp_rat_step` helper only reaches the gated struct, so no
other Rational program re-emits.

## No-regression proof

The union of emission changes since the adoption (`8e8b4bc95`, run
`20261122-142215`) is exactly **20 programs** (manifest diff by key). All 20 were
run through the corpus harness: 19 in the 22-program `uses_rational` set
(`grep -l 'Rational\|to_r' test/*.rb` ∩ emitted manifest keys) at 6 jobs, and
`test_range_sum_empty_float_seed` alone.

- 22-program run: **18 PASS / 4 BUILDFAIL**
- transitions vs the adopted baseline, all BUILDFAIL→PASS:
  `test_issue_3159`, `test_issue_3233`, `test_kernel_rational_string_
  zerodenom`, `test_poly_rational_arithmetic`, `test_rational_div_family`,
  `test_rational_step` (**this rung**), `test_rational_to_i_from_sum`,
  `test_typed_array_include_reopened_eq`
- `test_range_sum_empty_float_seed` BUILDFAIL → BUILDFAIL (unchanged)
- **0 PASS regressions**, 0 new DIFF, 0 REFUSED moved

The four remaining BUILDFAILs are the parked models, each unchanged:
`test_coerce_factory_and_explicit_call` (boxed container),
`test_int_step_rational` (step/enumerator VALUE model — still Crystal's own
`steppable.cr:76`), `test_issue_2934` (emitted-union member),
`test_nilclass_bool_ops_conversions` (the Complex value model).

## Derivation

Adopted `PASS 2,189 / DIFF 34 / EXITDIFF 2 / BUILDFAIL 104 / REFUSED 6,830`
+8 BUILDFAIL→PASS over the 20 changed programs ⇒ **HEAD measures PASS 2,197 /
DIFF 34 / EXITDIFF 2 / BUILDFAIL 96 / REFUSED 6,830**; the five classes sum to
9,159. The ledger is not re-baselined (no corpus run this turn).

## Process note (honest)

An intermediate command built its subset list as `cut -f2
test/crystal_emission_manifest.txt | grep '^test_'`, which is the FULL 9,159-key
corpus, not the emitted set (the manifest carries every program, `-` for a
refusal; the emitted keys are the ones whose hash is not `-`). That invocation
of `scripts/crystal_corpus.sh` ran ~15 minutes before it was killed: it wrote no
`results.txt`, touched no baseline, and is the reason the corrected list joins
`grep -v '^-'` against a `sed 's|^test/|test_|'` key transform.
