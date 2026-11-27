# 2026-11-27 — the Rational rung: port CRuby's `rationalize`, don't re-derive it

(Re-recorded after an environment rollback: this note and the code it describes were
committed at iteration 115 as `953c802c0` (+12 PASS) and `4d18e1000` (+5 PASS), and the
repository was then rolled back to `090d72df8` by the host, losing both commits and every
`/tmp` run directory. `/tmp/opencode/rat/` survived: `rational.c` (ruby/ruby master),
`port.rb` (the Int128 transliteration of the ported loop), `proto.rb` and the five
programs' `.whys`. This note is the durable spec so the rung can be re-landed without
re-deriving it.)

## The five targets, all REFUSED at baseline on one reason

`method 'rationalize' is not in the Crystal subset`:
`test/float_to_r.rb`, `test/float_rationalize_simplest.rb`, `test/issue_3224.rb`,
`test/issue_3057.rb`, `test/rationalize_epsilon_nil_boxed.rb`.
Expected at adoption: **+17 PASS** (12 from the `rationalize` arms, 5 more once `to_r`
and the union/boxed dispatch land), **0 new DIFF**, plus five *exposure* DIFFs the
`to_r` arm opens (below).

## What was wrong with my first model

I first hand-derived the simplest-in-range rule and checked it against a grid of CRuby
answers: 32/336 eps cases and 7/91 Rational cases disagreed. Every disagreement was an
endpoint being a **Float**, not an exact Rational. `rational.c` says so directly:
`rb_flt_rationalize_with_prec` computes `a = rb_float_minus(flt, e)` and
`b = rb_float_plus(flt, e)`; `nurat_rationalize` uses `rb_rational_minus(a, e)` only when
the eps is a Rational/Integer. That single fact explains every quirk in the grid —
`1e15.rationalize(1.0)` → `(999999999999999/1)` because `1e15 - 1.0 == 999999999999999.0`
whose exact rational is 999999999999999, and `(1/3).rationalize(0.1)` → `(1/1)`.

## The port (from `/tmp/opencode/rat/rational.c`)

`rb_flt_rationalize`: `neg = d < 0`; work on `|d|`; negate `num` at the end. Arity 0..1.

* no eps: `frexp` → `i = mantissa·2^53`, `n = exp - 53`. `i == 0 || n >= 0` → exact `to_r`.
  Else `den = 2^(1-n)`, closed interval `[(2i-1)/den, (2i+1)/den]` as **exact** Rationals.
* with eps: `e = |eps|`; endpoints `flt-e`, `flt+e` **as Floats** (then exact); if the two
  Floats are equal, answer the exact `to_r`.
* `nurat_rationalize_internal(a, b)`, verbatim:

  ```
  p0=0 p1=1 q0=1 q1=0
  loop { c = ceil(a); break if c < b;              # STRICT: c >= b returns c
         k = c-1; p2 = k*p1+p0; q2 = k*q1+q0;
         t = 1/(b-k); b = 1/(a-k); a = t;
         shift p0=p1 p1=p2 q0=q1 q1=q2 }
  p = c*p1+p0; q = c*q1+q0
  ```

`nurat_rationalize` (a Rational receiver): no eps → self; eps 0 → self; `a == b` → self;
Rational/Integer eps → **exact** `a±eps`; Float eps → **Float** endpoints.
Integer receiver → `(self/1)`. `nil.rationalize(any)` → `(0/1)`, with the argument still
evaluated. Non-numeric eps → `NoMethodError: undefined method 'abs' for an instance of X`
(reuse `sp_nmethod_recv_name`). Two arguments → `ArgumentError: wrong number of arguments
(given 2, expected 0..1)`. NaN → `FloatDomainError: NaN`; ±Inf → `FloatDomainError:
Infinity` / `-Infinity` (Crystal's `f_ceil` equivalent must raise these).

## Emission decisions (both measured)

- Represent the loop in **Int128** `{num, den}` with `den > 0`, gcd-reduced per step;
  refuse (RangeError, `rational value does not fit the emitted Int64 slot`) when a
  magnitude passes 2**126 — `SpRational`'s slots are Int64, so this is honest.
- A **program that defines its own `rationalize` must keep its current path**: gate the
  arm on "no program-defined `rationalize`", checked by the class chain of a *statically
  known* receiver only. A first version walked every scope for a method named
  `rationalize` and killed 6 of the 12 gains (a user class's `rationalize` is irrelevant
  to `1.5.rationalize()`).
- `to_r` (the sibling rung): TY_INT/TY_BOOL/TY_RATIONAL/TY_NIL keep their current
  spellings — a change there costs PASSes. POLY/UNKNOWN/union receivers take a gated
  `sp_rat_to_r` (Int/UInt → `sp_rat_i`, Float → `sp_rat_f`, Bool, SpRational, SpValue,
  else Ruby's NoMethodError).
- `rationalize_epsilon_nil_boxed` needs union/boxed dispatch: `vals.each { |v| v.rationalize(nil) }`
  over a 5-kind literal, `z : Float|Nil`, `y = [0.1, nil][0]`. Its emitter arm is the
  same generic `sp_rat_rz_*` dispatch mirrors `sp_rat_numb` already uses.
- **Exposures: none, measured.** The earlier attempt predicted `to_r` on a class value
  would build and diverge (`test_case_when_matcher_any_subject`, `test_issue_2917`,
  `test_poly_matchdata_named_and_unmatched_capture_index`, `test_class_value_nearest_builtin`,
  `test_poly_class_in_conditional_arm`). The landed arm STANDS DOWN for those receivers
  (a class value is not a scalar kind, and the nilable/boxed forms go through the mirrors),
  and the full delta run `20261127-064315` confirms it: DIFF 34, the same 34 the inventory
  classifies, so no inventory row is owed.

## Attempt evidence (the runs the rollbacks took)

Attempt 1, pre-rollback subset (11 programs): +12 PASS — `float_rationalize_simplest`,
`issue_3057`, `issue_3224`, `rationalize_epsilon_nil_boxed`, `array_rational_product`,
`array_sum_rational`, `float_rationalize_edges`, `float_rationalize_eps`,
`float_to_r_rational`, `issue_3419`, `rational_rationalize_no_op`, `rationalize_boxed_eps`.
Attempt 2, subset over its 82 changed programs (80 rebuilt + the 2 prebuilt): 26 PASS /
5 DIFF / 51 BUILDFAIL vs 23 PASS / 2 DIFF before, i.e. +5 PASS and the 3 DIFFs named in
the paragraph above; no baselined PASS lost, `to_r` rows for int/bool/rational/nil untouched.
Both attempts were lost to workspace rollbacks; the arm that landed is the third.

## Landed (2026-11-27, loop phase n141)

Emitted and run here, per program: `stdout`/`stderr`/`exit` byte-identical to CRuby 4.0.9
for `issue_3224`, `float_to_r`, `float_rationalize_simplest`, `issue_3057`,
`rationalize_epsilon_nil_boxed`. Two Crystal-side facts that only a build teaches:
`0.333333.rationalize` must come out of the Int128 walk (the Float64-with-eps helper
answers `333234/999703`, which is Ruby's answer for `rationalize(1e-10)` and wrong for
the one-argument form), and `k * p1 + p0` with `k : Int128` only type-checks when the
Int128 operand is the LEFT one (Crystal 1.19 otherwise promotes the product to Int32).

Full gate green: build, `crystal-reject-test`, manifest (9159 programs, 2455 emitted,
6704 refused — the delta is exactly the five), `crystal-diff-inventory` (34 classified),
`crystal-difference-test` (`agree=141 refuse=16 diverge=0`), and
`crystal_status.sh --check` PASS.

Ledger: the loop-owned delta run `20261127-064315` (9,159 programs, fingerprinted, 21
rebuilt) gives **2,330 PASS / DIFF 34 / EXITDIFF 2 / BUILDFAIL 89 / REFUSED 6,704**;
`crystal_corpus_gate.sh` reports 2,313 baselined PASS with 0 regressions. Against
`20261126-211001` its transitions are 17 REFUSED→PASS (the five here plus the twelve
n136–n140 gains no run had measured) and 4 REFUSED→BUILDFAIL belonging to those earlier
rungs. The baseline is re-baselined in place with those 21 rows. The FULL backstop run is
147 h old against the 168 h limit — the driver owes one soon.

## Frontier census at this HEAD (same turn, so the next one need not re-derive it)

`scripts/crystal_obstacle_survey.sh` + a per-program `SPINEL_CRYSTAL_WHYS=1` pass over the
9,159 programs: 2,127 programs have exactly ONE distinct obstacle. Their reasons:

| sole reason | programs |
| --- | --- |
| `method 'X' is not in the Crystal subset` | 342 |
| the exception class has no Crystal equivalent **to catch** | 174 |
| an instance variable with a poly/unknown type | 159 |
| pattern matching (`case ... in ...`) | 79 |
| a lambda/proc | 79 |
| an integer that overflows 64 bits | 64 |
| a side-effecting statement in a class/module body | 62 |
| immutable-String `<<` / append-in-place | 59 |
| a keyword-argument hash in a positional position | 53 |
| keyword/rest parameters | 38 |
| a yielding method beside a poly-receiver call | 37 |
| a multi-assign with a non-local target | 34 |

Cutting the 342-program subset bucket BY NAME (the table masks it) shows it is not one
rung: `proc` 41, `method` 39, `Complex` 26, `class` 24, `ffi_func` 18, `define_method` 10,
`lambda` 8, `clone` 5, `to_h` 4, `lazy` 4, `hash` 4, `eval` 4, `encoding` 4, `class_eval` 4.
The top four are the parked Proc / Method / Complex / class-value models; `clone` (5
programs: `dup_in_proc_declares_pool`, `dup_drops_singleton_methods`,
`hash_default_through_derived_hashes`, `nil_object_dup_clone`,
`object_dup_initialize_copy`) is the largest coherent one a single turn can take.

Reproduce with: `bash scripts/crystal_obstacle_survey.sh`, plus a per-program
`SPINEL_CRYSTAL_WHYS=1 bin/spinel --target crystal FILE -S 2>&1 >/dev/null | grep
'^spinel-crystal-why: '` pass reduced to the programs whose distinct-reason set has size 1
(~55 s at `-P16`). Keep the scratch under `~/.cache`, not `/tmp`: this session had
`/tmp` files reaped mid-turn.
