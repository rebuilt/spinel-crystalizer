# 2026-11-22 — n40: Comparable (`clamp` / `between?`) on the Rational value

## Question

Item 1 of the handoff names two single-method Rational rungs: `SpRational#clamp`
(`test_issue_3233`, first error `undefined method 'clamp' for SpRational`) and
`Rational#step` (`test_rational_step`, `undefined method 'step' for SpRational`).
The handoff also warns that Ruby may not answer `Rational#step` at all. Which of
the two is the emitter's seam, and can `clamp` be answered byte-identically?

## Measurements

1. **Ruby DOES answer `Rational#step`** (it is `Numeric#step`): CRuby 4.0.9 prints
   the exact sequence for `test/rational_step.rb` — block form yields
   `(1/2) (3/2) (5/2)` and answers self, the blockless form answers an
   Enumerator with `.to_a` / `.map`, a negative step descends, a zero step raises
   `ArgumentError`. So the warning was wrong about the answer, but the program is
   NOT a single-method rung: it needs the **step VALUE model** (the parked one,
   with `test_int_step_rational` and `test_int_step_blockless_enumerator`) —
   the blockless value must carry `to_a`, `map`, the exact element type
   (`(1/1)`, so Rational-stayed-Rational), and the block form must answer self.
   Not taken this turn.

2. **CRuby's Comparable surface for a Rational** (`/tmp/.../probe.rb`):

   | call | CRuby |
   |---|---|
   | `Rational(5,2).clamp(3, 1)` | `ArgumentError: min argument must be less than or equal to max argument` |
   | `Rational(5,2).clamp("a", 1)` | `ArgumentError: comparison of String with 1 failed` |
   | `Rational(5,2).clamp(1, "z")` | `ArgumentError: comparison of Integer with String failed` |
   | `Rational(5,2).clamp(nil, 2)` | `2` (a nil bound is "no bound") |
   | `Rational(5,2).between?(1, "z")` | `ArgumentError: comparison of Rational with String failed` |
   | `Rational(5,2) <=> "x"`, `"x" <=> Rational(5,2)` | `nil` |
   | `[Rational(5,2), "x"].sort` | `comparison of Rational with String failed` |
   | `["x", Rational(5,2)].sort` | `comparison of String with Rational failed` (the Rational by CLASS, not inspect) |

   Iteration 493's `sp_clamp_any` + `sp_between?` already encode exactly this
   order (min-vs-max first, nil bound = no bound, every compare through
   `sp_cmp_any`, `cmp_failed` on nil). The only missing fact is that
   **`sp_cmp_any` cannot compare an SpRational**: it falls through to
   `sp_cmp_user`, which RAISES. And the two emitter arms' `comparable` gate lists
   `TY_INT/TY_FLOAT/TY_STRING/TY_TIME` but not `TY_RATIONAL`, so the call is
   emitted directly on the value — the build error the handoff named.

3. **Hand-patch, build, RUN before touching C.** Emitted
   `bin/spinel --target crystal -S test/issue_3233.rb > a.cr 2>/dev/null`, then
   patched in (a) `sp_clamp_any` / `sp_between?` / `sp_cmp_any` / `sp_cmp_user`,
   (b) five Rational compare arms in `sp_cmp_any`:

   ```crystal
   if x.is_a?(SpRational) && y.is_a?(SpRational)
     rv = x <=> y
     return rv if rv
   elsif x.is_a?(SpRational) && y.is_a?(Int)   # ... and Float
     rv = x <=> y
     return rv if rv
   elsif y.is_a?(SpRational) && x.is_a?(Int)   # ... and Float
     rv = y <=> x
     return -rv if rv                           # Crystal's Int#<=> has no Rational arm
   end
   ```

   `crystal build --release` and the run are **byte-identical to CRuby**
   (`2 / 2.0 / (5/2) / true / 1`). Two notes the probe settled:
   - the REVERSED pair cannot write `-(y <=> x)` inline — `y <=> x` is `Int32?`
     and Crystal does not accept `-@` on a nilable at that position — so the
     value is bound first and negated inside `if rv`;
   - `x.is_a?(SpRational) || y.is_a?(SpRational)` does NOT narrow either side, so
     a typed helper called from there would bind the union and pick the generic
     overload. The arms must be `&&` pairs to narrow both operands.

## Landed (n40)

* `sp_cmp_any` (gated `uses_cmp_any`) gains the five Rational arms, emitted only
  when `g.uses_rational`, so no other program's comparator text moves. A pair the
  value cannot compare answers nil and falls through to `sp_cmp_user`, as Ruby's
  `cmp` does. This also FIXES a Rational pair sorting today: the pair used to
  raise `comparison of SpRational with SpRational failed` where Ruby sorts.
* The `clamp` and `between?` call-site arms' `comparable` gate accepts
  `TY_RATIONAL`.
* `sp_cmp_user` gets a Rational-aware spelling **only** when `uses_rational`
  (`cx = x.is_a?(SpRational) ? "Rational" : sp_ruby_class_name(x)`, and the same
  test on the right operand's class-name branch). The unconditional
  `sp_ruby_class_name` cannot name the gated value, and editing it would
  re-emit all 2,329 programs. The `else` branch is the current text VERBATIM, so
  every non-Rational program re-emits byte-identically. Verified against CRuby on
  all four error shapes (`min argument…`, `comparison of Integer with String
  failed`, `comparison of Rational with String failed` twice) — byte-identical.

## Result

* `test_issue_3233` BUILDFAIL→PASS, byte-identical to CRuby.
* Manifest delta **exactly two programs**: `test_issue_3233` and
  `test_rational_step` — the latter only because it already sets `uses_cmp_any`
  and `uses_rational`, so it re-emits with the new arms; its first error is
  unchanged (`undefined method 'step' for SpRational`), status stays BUILDFAIL.
* 177-program `rational|clamp|between|comparable|numeric` subset: 33 PASS,
  137 REFUSED, 5 BUILDFAIL, 2 DIFF, and the only transitions against the baseline
  are three forward steps (n38/n39's gains landing after the last adoption):
  `test_kernel_rational_string_zerodenom`, `test_poly_rational_arithmetic`,
  `test_rational_to_i_from_sum` BUILDFAIL→PASS. 0 regressions.

## Deriving HEAD's counts without a full run

No corpus run this turn, so instead of projecting from the previous entries'
prose, the three emitter commits since the adoption (`6eb3533f8` n38,
`72f489ffd` n39, this one) were asked which programs they re-emit at all —
`git show <c> -- test/crystal_emission_manifest.txt`, keys off the tab: **20
programs**, the union of n38's 19 rows, n39's 1 and this turn's 2. Every other
program's emitted `.cr` is byte-identical to the adopted run's, so its verdict
cannot have moved (the harness's cache key is exactly that hash plus the test
source plus the toolchain fingerprint). Running those 20 through the corpus
harness at HEAD (`bash scripts/crystal_corpus.sh <list> <dir> 4`) reports
14 PASS / 6 BUILDFAIL, and against the adopted baseline the transitions are

| program | baseline | HEAD |
| --- | --- | --- |
| `test_issue_3159` | BUILDFAIL | PASS |
| `test_issue_3233` | BUILDFAIL | PASS |
| `test_kernel_rational_string_zerodenom` | BUILDFAIL | PASS |
| `test_poly_rational_arithmetic` | BUILDFAIL | PASS |
| `test_rational_to_i_from_sum` | BUILDFAIL | PASS |
| `test_typed_array_include_reopened_eq` | BUILDFAIL | PASS |

with 8 PASSes held (`int_case_eq_rational`, `issue_2918`, `issue_3186`,
`issue_3308_mixed_fold_seed`, `nil_to_r_rational`, `rational_ctor_exact`,
`rational_reduce_wide_and_min`, `typed_array_include_rational_reopen_float`)
and 6 BUILDFAILs held (`coerce_factory_and_explicit_call`,
`int_step_rational`, `issue_2934`, `range_sum_empty_float_seed`,
`rational_div_family`, `rational_step`). So HEAD is
**PASS 2,195 / DIFF 34 / EXITDIFF 2 / BUILDFAIL 98 / REFUSED 6,830**, and the
five classes sum to the corpus's 9,159 — the derivation is closed, and 0
REFUSED moved.

**Correction this records:** n39's entry credited `test_rational_div_family`
with BUILDFAIL→PASS. It is BUILDFAIL at HEAD; its first error is now

```
Error: can't use Int in unions yet, use a more specific type
```

from the gated struct's own `def quo(o : SpRational | Int) : SpRational` and
`def div(o : SpRational | Int) : Int64` (n35's helpers). No program called
either method before, so nothing built it; the moment one does, the signature
itself is the error. The fix is separate `SpRational` / `Int` (and where Ruby
answers a Float, `Float64`) overloads — NOT re-spelling the restriction
`Int64`, which would change what the method accepts.

## Second probe: the `rational_div_family` ladder (measured, NOT landed)

One item per turn, so this was measured only. `test_rational_div_family` is the
`SpRational | Int` union error's only reacher, and hand-patching the emitted
`.cr` step by step showed the whole ladder and its payoff:

| patch | `crystal build --no-codegen` | run vs CRuby |
| --- | --- | --- |
| as emitted | `can't use Int in unions yet` | — |
| `quo`/`div` split into `SpRational` + `Int` overloads | `expected argument #1 to 'SpRational#quo' to be Int or SpRational, not Float64` | — |
| + `Float` overloads | `method SpRational#div must return Int64 but it is returning Float64` (`Float` = `Float32 \| Float64`, `Float32#floor` → `Int32`) | — |
| + `Float64`-shaped bodies | `method SpRational.round_i must return Int64 but it is returning Int32` | — |
| + `round_i` answering `.to_i64` with `_i128` literals | **clean** | first 23 lines byte-identical, then `ArgumentError: negative argument` at `trcm1(Rational(157, 2))` |

CRuby's answers for the remaining pieces (probed on `Rational(157, 2)`):
`truncate(-1) == 70`, `truncate(-2) == 0`, `floor(-1) == 70`, `ceil(-1) == 80`,
`round(-1) == 80`, `truncate(1) == (157/2)`, `(3/4).quo(0.5) == 1.5`,
`(7/2).div(1.5) == 2`, `(3/4).quo(2) == (3/8)`, and `quo(0)`/`div(0)` →
`ZeroDivisionError: divided by 0`. The emitter raises `ArgumentError: negative
argument` for a negative precision in `floor`/`ceil`/`truncate` (wrong) and
already gets `round(-1)` right, so the shape to copy is in the same struct.
Full list in `## NEXT` item 1.

## Recorded gap

`sp_ruby_class_name` (unconditional prelude) still renders an SpRational as
`SpRational`. Every reachable comparison/print path the emitter routes through
`sp_cmp_user` is fixed above; a path that calls `sp_ruby_class_name` on the value
directly (e.g. `Rational(1,2).class` reaching the shim) would name `SpRational`,
and fixing it there means a whole-corpus re-emission.
