# 2026-11-23 — phase n47: `Hash#key?` on the boxed hash carrier (experiment)

## Frontier re-survey (Item 1 of the iteration-13 handoff)

Two repo tools, run fresh:

```
scripts/crystal_buildfail_survey.sh .agent-loop/corpus/20261122-142215 2
scripts/crystal_obstacle_survey.sh
```

**BUILDFAIL: 104 programs, 100 of them singletons**; the largest first-error
cluster is 2 (`undefined method 'zero' for SpRational.class`, and the
`Pointer(#copy_from` key-kind pair). The BUILDFAIL frontier is exhausted as
clusters — every remaining item is a one-program seam.

**Refusal: 6,837 refused, 2,363 with a single obstacle.** The repo survey
collapses every quoted name to `'X'`, which merges ~488 unrelated methods into
one useless bucket, so I re-ran the same aggregation keeping the names verbatim
(`/tmp/opencode/n47/named.sh`, same awk, no `gsub(/'[^']*'/, "'X'")`). The real
sole-obstacle buckets:

```
169  an instance variable with a poly/unknown type          (representation)
 94  the exception class 'NoMethodError' has no Crystal equivalent to catch
 82  a lambda/proc                                           (do-not-touch)
 79  pattern matching (`case ... in ...`)
 65  method '<<' ... Crystal's String is immutable           (mutable-String model)
 63  a side-effecting statement in a class/module body
 62  an integer that overflows 64 bits
 51  a keyword-argument hash in a positional position
 46  the exception class 'TypeError' ... no equivalent to catch
 39  method 'method'                                         (do-not-touch)
 38  method 'proc'                                           (proc VALUE, do-not-touch)
 11  Hash#key? on a boxed value (Crystal defines only has_key?, and the
      dispatch seam has no arm for it)
```

The named buckets above the 11 are each a parked representation rung or on the
handoff's do-not-touch list. **`Hash#key?` is the largest bucket that is a
single named emitter gap**: 129 programs mention it, and **exactly 10 have it as
their ONLY obstacle** — the upper bound on the gain, with no representation
change behind it.

## The discriminating probe

Question: on the boxed hash carrier (`Hash(SpValue, SpValue)`, the spelling the
emitter already pins for a hash a nil key reaches), what is Ruby's `key?`?

The carrier stores `h[sp_box(k)] = sp_box(v)` (`sp_hash_store_any`), so the
naive reading is `h.has_key?(sp_box(k))`. Probed by appending to a real emitted
program (its own prelude, so `SpValue`, `sp_box` and the `Raw` union are the
emitter's):

```crystal
h = Hash(SpValue, SpValue).new
h[sp_box(3_i64)] = sp_box(100_i64); h[sp_box(nil)] = sp_box(7_i64)
h[sp_box(1_i64)] = sp_box(9_i64)
p h.has_key?(sp_box(3_i64)) / (nil) / (4_i64) / ("3") / (1.0) / (3.0)
```

Answer: `true true false false` **then `true true` where CRuby answers
`false false`** — `SpValue` is a struct over the `Raw` union, so `sp_box(1.0)`
hashes equal to `sp_box(1_i64)` and Crystal's `has_key?` compares with `==`.
Ruby's Hash key protocol is `eql?`+`hash`, and `1.eql?(1.0)` is false. The
spelling therefore **is not** `has_key?(sp_box(k))`.

The emitter already owns a Ruby-faithful comparison for exactly this: the
gated `sp_hash_key_eq(a, b)` ("An Integer never equals a Float or a Bool, unlike
Crystal's `==`") that `sp_hash_key_find` uses for a typed `Hash(K, V)` whose key
type disagrees with the argument. Reusing it over the carrier's keys reproduces
Ruby on all six probed cases.

Conclusion: emit `sp_hash_key_p(<recv>, <key>)` — a gated helper that unwraps
each stored SpValue to its raw Ruby value (and an `SpStr` to its String) and
locates the key with `sp_hash_key_eq`. Gate the emitter arm on
`cr_recv_pin_kind(g, recv) == 2` (the pinned **hash** carrier) so a boxed
non-hash SpValue keeps its named refusal, and emit the key nil-tolerantly:
`seen.key?(x)` with a nil `x` must read the nil key, not assert.

## Targets (the 10 sole-obstacle programs)

```
test/hash_nil_key_method_answer_rescue_mod.rb   test/hash_nil_key_caller_local.rb
test/hash_nil_key_method_answer_case.rb         test/hash_nil_key_method_answer_rescue_mod_bare.rb
test/hash_nil_key_method_answer_logic.rb        test/hash_nil_key_method_answer_logic_bare.rb
test/hash_empty_literal_alias_key.rb            test/hash_nil_key_method_answer_elsif_ladder.rb
test/hash_nil_key_method_answer_begin.rb        test/empty_hash_param_default.rb
```

## Measured outcome (same day) -- REVERTED

The arm was implemented (`uses_hash_key_boxed` flag, gated `sp_hash_key_raw` /
`sp_hash_key_p` helpers, emitter arm gated on `cr_recv_pin_kind(g, recv) == 2`,
key emitted with `nil_ok = 1`; 85 lines, kept as
`2026-11-23-boxed-hash-key-p.patch`) and the 10 targets were run through the
corpus harness: **1 PASS / 7 DIFF / 2 BUILDFAIL**.

Both failure causes are a *second, runtime* seam the refusal survey cannot see:

1. **7 DIFF** -- every one dies at run time with `Unhandled exception: Index out
   of bounds (IndexError)`. The programs read an array literal at a COMPUTED
   index that is always past the end (`b = [5, 6][ARGV.size + 7]`, in
   `test/hash_nil_key_caller_local.rb:20` and its eight siblings). Ruby answers
   nil; the emitter spells a computed index read `a[i]`, which raises. That is
   the parked out-of-range-read rung (iterations 592, 594, 596, 604-607): the
   read half needs `[]?` plus a nil-tolerant USE, and 592 measured that a
   nilable read alone regresses six baselined PASSes, 607 that the local form
   turns `test_user_eq_on_nil_slot` into a refusal. **The `key?` refusal was
   load-bearing**: it hid this seam, so lifting it alone turns 7 honest
   REFUSEDs into wrong answers, which the loop forbids.
2. **1 BUILDFAIL** -- `expected argument #1 to 'Hash(SpValue, SpValue)#[]=' to be
   SpValue, not Int64`: the arm fixed the READ; the same programs' STORE
   (`seen[x] = i`) into the pinned carrier is still emitted raw. Small and real,
   but useless while (1) stands.

Conclusion and discipline note: the obstacle survey counts only **emitter**
obstacles, so a "sole obstacle" bucket overstates a rung's gain whenever the
program's remaining seam is a RUNTIME one. Ten programs whose printed first
obstacle is `key?` are in fact ten programs behind the parked out-of-range-read
model. Land `key?` as part of that rung (or after it), not before.

## Frontier re-survey at HEAD (measured, not from the stale run)

The BUILDFAIL survey over the adopted run `20261122-142215` is stale. Re-running
its 104 BUILDFAIL programs at HEAD through the corpus harness: **94 still
BUILDFAIL, 10 now PASS** (`test_issue_3159`, `test_issue_3233`,
`test_kernel_rational_string_zerodenom`, `test_poly_array_splice_equal_length`,
`test_poly_ivar_slice_bound`, `test_poly_rational_arithmetic`,
`test_rational_div_family`, `test_rational_step`, `test_rational_to_i_from_sum`,
`test_typed_array_include_reopened_eq` -- the uncredited Rational/Time rungs).
That confirms HEAD's `BUILDFAIL 94`. `crystal_buildfail_survey.sh` over the fresh
results: **largest cluster 2** (`Pointer#copy_from` argument), **92 singletons**
across 94 -- the BUILDFAIL frontier is a long tail, every one of them a
boxed-container / emitted-union / value-model singleton, so there is no
cheap cluster left there.

Sole-obstacle buckets (emitter refusals only, names kept verbatim): 169 poly or
unknown-typed ivar, ~90 `rescue NoMethodError`, ~46 `rescue TypeError`, 82
lambda/proc, 79 pattern matching, 65 immutable-String `<<`, 63 class-body
statement, 62 64-bit overflow, 51 keyword-argument hash, 39 `method`, 38 `proc`.
The two exception-catch buckets are the largest PASS-shaped opportunity and are
exactly STATE's Item 2: the emitter must raise Ruby's NoMethodError at its own
call sites before the class can be claimed as catchable.

## Full-corpus confirmation of the same verdict (same day)

A delta corpus run measured the arm over all 9,159 programs, against the adopted
`20261122-142215` baseline: **PASS 2,201 / DIFF 41 / EXITDIFF 2 / BUILDFAIL 96 /
REFUSED 6,819**. Stripping the transitions already landed at HEAD (10
BUILDFAIL->PASS from the uncredited Rational/Time rungs, 1 DIFF->PASS from n45),
the arm's own effect is exactly:

```
  1 REFUSED -> PASS        test_hash_empty_literal_alias_key
  8 REFUSED -> DIFF        hash_nil_key_method_answer_{begin,case,elsif_ladder,
                          logic,logic_bare,rescue_mod,rescue_mod_bare},
                          hash_nil_key_method_answer_beside_literal
  2 REFUSED -> BUILDFAIL   hash_nil_key_caller_local, empty_hash_param_default
```

**+1 PASS for 8 wrong answers**: the trade the loop forbids, now confirmed at
full scale, not just in a 10-program subset. The arm stays in
`2026-11-23-boxed-hash-key-p.patch` for whoever lands the out-of-range read.

## Trap: a revert that does not rebuild `bin/spinel` measures the reverted arm

That delta run was invalid as a HEAD measurement -- the `git stash` revert left
`bin/spinel` older than `src/codegen_crystal.c`, so the *proof binary still
carried the arm* (`strings bin/spinel | grep -c sp_hash_key_p` returned 2). The
numbers above are the arm's, and HEAD's own were read out of them by removing the
arm's 11 programs. Discipline for every future turn: after a revert, `make -j
bin/spinel` before any measurement, and prove it with that one-second `strings`
check against the helper the reverted arm introduced. The binary is rebuilt at
HEAD (`ad580f884`) and the check now returns 0.

HEAD's counts, attributed and measured: **PASS 2,200 / DIFF 33 / EXITDIFF 2 /
BUILDFAIL 94 / REFUSED 6,830** -- 0 PASS regressions against the adopted 2,189.
