# 2026-11-23 — Rational readers on a union receiver (phase n54)

## Frontier

`scripts/crystal_buildfail_survey.sh .agent-loop/corpus/20261123-031454`: 94
BUILDFAILs, **92 of them singletons**; the only cluster of size 2 is the
`Pointer(Int64)#copy_from` pair (`test_array_concat_boxed_into_nilable_number`,
`test_array_concat_boxed_numeric_reads`) — Crystal's own `Array#concat` with a
receiver `Array(Int64)` and an argument `Array(Int64 | Nil)`. One member is
already PASS at HEAD (phase n53), so the cluster's remaining member is a
single-program item, not a family.

## Experiment 1 — the nilable-carrier twin of n53 (DISPROVED as one item)

Hypothesis: `a.concat(src)` where `src` may hold nil needs only the concat arm,
mirroring n53's boxed-carrier rule.

Probe: `bin/spinel --target crystal test/array_concat_boxed_into_nilable_number.rb`
emits

    def feed(into : Array(Int64), bytes)
      into.concat(bytes)

with the caller `a = [1_i64, 2_i64]`. Two things are missing, not one:

1. the *growth fact* — nothing in `cr_scan_gap_params` asks whether the callee's
   body grows its parameter **through a `concat`**: `cr_callee_param_gap_store`
   (codegen_crystal.c:6802) only recognises an index store past the literal, and
   it is consulted at exactly one site (the literal-argument branch, :7294);
2. the *local widening* — `cr_scan_gap_arrays` (:7113) widens a literal-backed
   local only when the local's own store grows it (`lit ? k > en : k >= 1`) or a
   store value may answer nil (`cr_local_store_may_nil`). A local merely *handed*
   to a growing callee is never widened, and the parameter annotation cannot
   widen alone: Crystal's `Array` is invariant, so `feed(a, …)` with
   `a : Array(Int64)` against `into : Array(Int64?)` is a type error.

Conclusion: two coordinated pieces, one of them on the local-declaration hot path
where the gap canaries live (`iter_bound_evaluated_once`,
`or_default_never_nil`). Too wide for one turn; recorded as the next rung's shape
rather than landed.

## Experiment 2 — a boxed bitwise `|` (DISPROVED for this turn)

`test_bundle_classd_19` fails at `h.x | 256_i64` — `undefined method '|' for
SpValue`. The `sp_add_any`/`sp_sub_any` family (prelude :52036+) shows the shape,
but `Integer | Integer` answers an Integer while `true | nil` answers a Bool, and
the receiver is boxed, so the helper's static return type is `Int64 | Bool`.
Feeding that union into the program's own unannotated method re-types its
parameter, so the gain is uncertain and the blast radius (every boxed `|` in the
corpus) is not. Not landed.

## Landed rung — `numerator` / `denominator` across a union with a Rational

Discriminating probe:

    $ bin/spinel --target crystal test/issue_2934.rb -S > p.cr && crystal build p.cr
    Error: undefined method 'numerator' for Int64 (compile-time type is (Int64 | SpRational))

The Rational VALUE model is already complete (`struct SpRational` carries
`numerator`/`denominator`, `sp_rat_f` converts a Float to the exact fraction Ruby
reads): the only gap is a receiver the emitter spells as a UNION, because
Crystal types `arr[0]` the whole element union while the analyzer only reports
the picked element. Ruby answers each arm's own reader — `Integer#numerator` is
itself, `Integer#denominator` is 1, `Float#numerator` is the exact fraction's.

Pieces:

* `cr_elem_may_rational` (beside `cr_may_rational`, :5730) — an index read whose
  receiver is an array LITERAL, written inline or through a single-write local,
  with an element the analyzer types `TY_RATIONAL`. This is the container-side
  twin of the parameter evidence `cr_scan_rat_params` already collects; the
  analyzer's type for the read itself says nothing about the fraction.
* one emitter arm (just before the poly/union `sp_*_any` name table, :32716):
  zero-argument `numerator`/`denominator`, receiver POLY/UNKNOWN/emitted-union,
  Rational evidence from either predicate, and no program method of the name.
* `sp_rat_numb` / `sp_rat_denom` in the existing `uses_rational` prelude block —
  one `Int64`-annotated answer each: `SpValue` unwraps and recurses (a boxed
  Rational reads its own terms), `SpRational` answers `num`/`den`, `Int` answers
  itself/1, `Float` goes through `sp_rat_f`, anything else raises Ruby's
  `undefined method 'numerator' for <receiver>` through the existing
  `sp_nmethod_recv_name` (`uses_nmethod_recv_name`), the one spelling every other
  missing-method arm uses. A first version wrote its own `sp_rat_kind_name` that
  printed a class name where CRuby 4.0.9 prints `an instance of String`, and a
  Symbol as `:sym` where the measured rule (experiments/2026-11-20-nometh-
  receiver-name.md) says a Symbol is NOT special — replaced before landing.

A concrete `SpRational` receiver is untouched (the struct's own methods already
answer), and a receiver with no Rational in sight never reaches the arm, because
both evidence predicates require an actual `TY_RATIONAL` in the program.

Measured: `test_issue_2934` BUILDFAIL→PASS, byte-identical to CRuby 4.0.9
(`2`, `3`, `7`, `1`). The 539-program `Rational`/`numerator`/`denominator`/
`to_r`/`rationalize` family moves exactly one way — that gain — over 534
compared baseline rows, **0 PASS regressions**; the five `test_promote_*`
programs in the family are newer than the baseline and stay REFUSED.

Ceiling kept honest: a `Float#numerator` whose exact fraction does not fit the
emitted Int64 slot raises `RangeError` (the existing `SpRational.build`
ceiling), where CRuby answers a Bignum — the parked big-value model, not this
rung.
