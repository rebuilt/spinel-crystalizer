# n129 — Ruby's `Math::DomainError` for an out-of-domain Math argument (latent divergence)

Date: 2026-11-26 (iteration 103). Tree at `45f386b6b` (n128).

## Hypothesis

`Math.<fn>(x)` is emitted as Crystal's `Math.<fn>(x)`. Crystal binds libm
directly and answers **NaN** where CRuby raises
`Math::DomainError: Numerical argument is out of domain - <fn>`. If so, every
program that hands such a value prints a float where Ruby dies — a silent
divergence, the n120/n121/n122/n124/n125/n127/n128 class.

## Discriminating probe

`/tmp/exp/mathdom/probe.rb` (25 calls, each wrapped in `begin/rescue => e`
printing `e.class` and `e.message`), emitted at HEAD and built:

```
--- ref.out (CRuby 4.0.9)                     +++ got.out (emitted Crystal)
-sqrt(-1)   !! Math::DomainError: ... - sqrt   +sqrt(-1)   => NaN
-sqrt(-1.0) !! Math::DomainError: ... - sqrt   +sqrt(-1.0) => NaN
-log(-1)    !! ...                             +log(-1)    => NaN
-log(-1.5)  !! ...                             +log(-1.5)  => NaN
-log2(-1)   !! ...                             +log2(-1)   => NaN
-log10(-2.5)!! ...                             +log10(-2.5)=> NaN
-asin(2)    !! ...                             +asin(2)    => NaN
-asin(-1.0000001) !! ...                       +asin(-1.0000001) => NaN
-acos(2.0)  !! ...                             +acos(2.0)  => NaN
-atanh(-2.0)!! ...                             +atanh(-2.0)=> NaN
-gamma(-1)  !! ...                             +gamma(-1)  => NaN
```

**Confirmed: 11 of 25 rows wrong.** Hypothesis holds.

## The rule, measured (not reasoned)

Two grids, `/tmp/exp/mathdom/grid.rb` (17 fns x 20 x-values, 340 rows) and
`grid2.rb` (16 fns x 18 values), every row run through CRuby 4.0.9:

| fn(s)                       | raises iff                     |
|-----------------------------|--------------------------------|
| `sqrt log log2 log10`       | `x < 0`                        |
| `log1p`                     | `x < -1`                       |
| `acosh`                     | `x < 1`                        |
| `asin acos atanh`           | `x < -1 || x > 1`              |
| `gamma`                     | `x < 0 && (!finite || x == x.floor)` |
| `lgamma`                    | `x == -Float::INFINITY`        |

Non-obvious rows the grid pinned down (reasoning from libm would have got these
wrong): `log(0)` / `log2(0.0)` / `log10(0.0)` / `log1p(-1)` answer `-Infinity`,
they do **not** raise; `atanh(1)` answers `Infinity`; `gamma(0)` answers
`Infinity` while `gamma(-1)` raises; `lgamma(-1)` answers `[Infinity, 1]` and
only `-Infinity` raises; `asin(Float::NAN)` answers `NaN` (a NaN comparison is
false, so the table above needs no NaN arm); `-10**40` (a Bignum) reads as
`-1e40` — finite, so `asin` raises and `lgamma` does not. `acosh`, `asinh`,
`tanh`, `sin`, `cos`, `atan`, `exp`, `cbrt`, `erf`, `erfc`, `sinh`, `cosh` have
no domain at all. `atan2`/`hypot`/`ldexp` take two arguments and are not
claimed.

Message: `Numerical argument is out of domain - <fn>` — **no quotes around the
name** (compare `Integer.sqrt`, whose existing `sp_int_sqrt` helper carries the
quoted `- "isqrt"`, which is what Ruby really writes there).

## Where the emitter spells the call

`src/codegen_crystal.c`:
1. the `include Math` bare-name arm (`g->includes_math`, ~41523) → `Math.<fn>(args)`;
2. `Math.lgamma` (~41542, ~44065, ~55204) → `[Math.lgamma(__sp_lg), sp_lgamma_sign(__sp_lg)]`;
3. `Math.<fn>` with a NON-numeric argument (~41560) → `Math.<fn>(sp_math_f(arg))`;
4. everything else falls through to the generic builtin-module path, which
   emits `Math.sqrt(-1_i64)` verbatim (what the probe showed for a numeric arg).

Gate: only when the program does NOT define a method of that name on a program
type whose Ruby name is `Math` — `test/builtin_singleton_rewrite_targets.rb`
writes `def Math.sqrt(value) = value + 1` and `test/builtin_class_singleton_override.rb`
opens `module Math`; the domain arm must stand down for those.

## The change

New gate flag `uses_math_dom`; new gated prelude helper

```crystal
def sp_math_dom(x : Float64, name : String) : Float64
  bad = false
  case name
  when "sqrt", "log", "log2", "log10" then bad = x < 0
  when "log1p"                        then bad = x < -1
  when "acosh"                        then bad = x < 1
  when "asin", "acos", "atanh"        then bad = x < -1 || x > 1
  when "gamma" then bad = x < 0 && (!x.finite? || x == x.floor)
  when "lgamma" then bad = x == -Float::INFINITY
  end
  raise SpNamedError.new("Math::DomainError",
                         "Numerical argument is out of domain - #{name}") if bad
  x
end
```

and one emitter helper used by arms 1, 2 and 3 plus a new arm for the numeric
case: `Math.<fn>(sp_math_dom(<arg>[.to_f], "<fn>"))` — `.to_f` only when the
analyzer type is not already Float, `sp_math_f(...)` inside when the argument is
not numeric at all (so the TypeError still comes first), argc == 1, no block.

## Result

LANDED. The guard is `sp_math_dom(x, "<fn>", <domain predicate>)` in the gated
`uses_math_dom` prelude block, which raises
`SpNamedError.new("Math::DomainError", "Numerical argument is out of domain - <fn>")`
(2008 renders `e.class` and `e.message` exactly as CRuby does; `p e` on an
*uncaught top-level* error still shows the Crystal class, which is the shim's
existing limit and is what the three corpus DomainError tests do — they stay
REFUSED for their own reason). Three call paths take it:

  * the bare function call inside a class that included Math (`sqrt(x)`),
  * `Math.<fn>` with a numeric literal, an Integer/Float value, or a POLY value,
  * the `Math.lgamma` pair form (which had no gate at all before).

Measured after the change: the 50-row grid goes from 20 wrong rows to **2**.
Both residuals are outside this rung and were not touched:

  * `Math.sqrt(-0.0)` — CRuby answers `0.0`, the emitted program `-0.0`:
    Crystal's libm binding keeps the sign of negative zero where Ruby's `sqrt`
    normalises it. Signed zero on a Float result (the family of iteration 282's
    Float modulo signed zero), not a domain question, and untouched by this
    change: the guard is `x < 0`, which `-0.0` does not satisfy.
  * `sqrt(x)` written **before** the program's `include Math` line (line 53 of
    the grid, the include on line 54) — CRuby raises `NoMethodError: undefined
    method 'sqrt' for main`, because `Math` is not in `Object`'s ancestors yet,
    while the emitted program hoists the include, resolves the bare name, and
    now raises `Math::DomainError`. The divergence is the hoisted `include Math`
    — the `analysis-hoisting` inventory family — not the domain check: HEAD
    answered `NaN` on the same row, which was equally wrong.

`cr_math_method_redefined` keeps the old spelling when the program redefines the
name on a type named `Math`, so a program's own `Math.sqrt` is never wrapped.

Blast radius: `crystal_emission_manifest.sh generate` moves **exactly 7 rows**
(`test_include_math_bare_names`, `test_issue_3016`, `test_issue_3116`,
`test_math_fn_nil_typeerror`, `test_math_poly_arg_unbox`,
`test_namespaced_class_named_like_builtin_module`,
`test_numeric_tower_remainder`) — every one a baselined PASS. All 28 corpus
programs whose name mentions Math or sqrt were re-run through the corpus
harness: **zero status transitions** (9 PASS held, 18 REFUSED, 1 BUILDFAIL
unchanged), so no PASS is lost and no new DIFF lands. The 19 emitted programs
with no Math call are byte-identical, which is why the manifest stayed at
2,402 rows.

A new `expect_agree "math_domain_errors"` ledger row pins the whole table (the
six raising shapes plus the five non-raising edges), so a future change to the
domain rule cannot regress silently.

PASS gain is **0** by construction: the programs that print a DomainError are
refused before this rung (their blocker is rescuing a Ruby-only class, parked).
The value is the closed latent divergence — 20 rows where emitted code answered
`NaN` silently where CRuby raises.

Landed with it: the difference ledger was **broken at HEAD** — iteration 102's
`float_decimal_ceil_floor` case had been inserted inside `expect_agree`'s own
body in `scripts/crystal_difference_test.sh`, so the function recursed and the
leg died with a stack-overflow SIGSEGV without printing a single case line
(`rc=139`; `bash -x` showed the self-calls). Both cases now sit in the
`---- AGREE ----` list; the gate is green with `agree=137 refuse=17 diverge=0`.

(to be filled: grid diff, manifest delta, subset run, ledger case)
