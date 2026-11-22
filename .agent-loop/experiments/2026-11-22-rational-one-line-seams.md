# 2026-11-22 — the Rational rung, third slice: n37's three one-line seams

Item 1 of the handoff at HEAD `8e8b4bc95` (adoption of `20261122-142215`,
2,189 PASS). n37's table names each of n36's twelve exposures by its FIRST build
error; three of them are one-line seams. Reproduction recipe (the fast one):

    bin/spinel --target crystal -S test/<t>.rb > <t>.cr   # never -o, never merged stderr
    crystal build --no-codegen <t>.cr                     # same first error, ~5x faster

## (a) `Char#ascii_digit?` does not exist — n36's own parse helper is broken

Probed on this Crystal 1.19.1:

    "7"[0].ascii_number?  #=> true      "a"[0].ascii_number?  #=> false
    "/"[0].ascii_number?  #=> false     "٣"[0].ascii_number?  #=> false
    Char#digit? / Char#ascii_digit?      #=> undefined method

`ascii_number?` is exactly the ASCII-digit predicate Ruby's `Rational(String)`
parse wants (the Arabic-Indic digit is NOT a digit there either). The helper
`sp_rat_s` calls it at four sites (`src/codegen_crystal.c:58600/:58609/:58623/
:58642`), so EVERY program that parses a Rational out of a String is a build
error. Measured: hand-patching the four sites makes `test_kernel_rational_string_zerodenom`
build (`--no-codegen` clean) and run **byte-identical to CRuby**.

## (b) `SpRational.self.zero` — Crystal's `Enumerable#sum` seeds with `T.zero`

`enumerable.cr:1792` → `sum additive_identity(Reflect(T))` → `T.zero` when the
type has no `additive_identity`. Two programs name it (`issue_3159`,
`rational_to_i_from_sum`).

MEASURED FIRST, per the handoff: Ruby's `[].sum` is the Integer `0` while
Crystal's `Array(T)#sum` answers `T.zero`, so a `(0/1)` seed is a divergence on
an EMPTY receiver. Every `sum` receiver in the corpus's Rational family is a
NON-EMPTY literal (`[[R(1,2),R(1,3)]][0]`, `[R(7,2)]`, `[R(-7,2)]`, and the
`inject(:+)` over `[R(1,2),R(1,4)]`), so the seed never shows: hand-patched,
`test_issue_3159` runs **byte-identical to CRuby**. No program that builds today
calls `Array(SpRational)#sum` at all (both are BUILDFAIL for exactly that
reason), so adding `self.zero` cannot move a baselined PASS. The empty-receiver
answer stays a recorded latent gap (Ruby `0`, emitted `(0/1)`).

## (c) `undefined constant Rational` — the node that asks is the `is_a?` fold

`test_typed_array_include_reopened_eq` emits `if o.is_a?(Rational)` twice, from
`def ==(o) = o.is_a?(Rational) ? false : super`. It is NOT an `include?`
argument and not a class-value fold: the `is_a?/kind_of?/instance_of?` arm
(`src/codegen_crystal.c:37726`) emits the constant "as-is" for a builtin name —
the `exact[][]` table it carries has no Rational row, and the `Regexp`→`Regex`
arm right beside it is the precedent. The emitted type for Ruby's Rational IS
`SpRational` (a reopened `class Rational` is emitted INTO `struct SpRational` —
verified in the emitted file: the program's `def ==(o) = false` lands at
`struct SpRational`'s line 2317), so the fold spells `SpRational` and sets
`uses_rational` so the struct is emitted. Hand-patched, the program builds and
runs **byte-identical to CRuby** (`false`, `nil`, `false`, `true`).

## The paired seam (b) exposes: `sp_to_i_any` / `sp_to_f_any` with an SpRational

With `self.zero` alone, `rational_to_i_from_sum` builds and then CRASHES:
`r = [R(7,2)].sum()` is poly, so `r.to_i` emits `sp_to_i_any(r)` and the generic
arm raises `undefined method 'to_i' for an instance of SpRational` — a
BUILDFAIL→crash step, which the ledger counts as a DIFF. That is a worse answer
than the build error, so the fix ships paired with the two gated overloads,
exactly the shape `uses_to_i_time`/`uses_to_f_time` already use for `Time`:

    if (g.uses_to_i_any && g.uses_rational)  def sp_to_i_any(x : SpRational) : Int64;  x.to_i;  end
    if (g.uses_to_f_any && g.uses_rational)  def sp_to_f_any(x : SpRational) : Float64; x.to_f; end

Hand-patched with all four pieces, `rational_to_i_from_sum` is byte-identical
(`(7/2) 3 3 3 3.5 (3/4) 0 -3 -3`). The `&&` gate keeps the manifest delta inside
the Rational family, as n37's fold rung did.

## Result after implementing (all four pieces)

Family census (`grep -ln "Rational\|\.to_r\|rationalize" test/*.rb`, 235
programs; 10 PASS + 12 BUILDFAIL + 208 REFUSED at the adopted baseline).

`crystal_emission_manifest.sh generate`: 2,329 emitted / 6,830 refused (both
unchanged) with a delta of **exactly 20 rows**, every one of them a
`uses_rational` program (the `self.zero` reader sits in that block). The 20 are
12 BUILDFAIL + 8 PASS at the adopted baseline. A 20-program corpus run
(`scripts/crystal_corpus.sh <delta> ... 4`):

    BUILDFAIL 8   PASS 12

with exactly four transitions, all BUILDFAIL→PASS — `test_issue_3159`,
`test_kernel_rational_string_zerodenom`, `test_rational_to_i_from_sum`,
`test_typed_array_include_reopened_eq` — the 8 baselined PASSes held, 0 new
DIFF, 0 refusal moved. HEAD therefore reads 2,193 PASS / DIFF 34 / EXITDIFF 2 /
BUILDFAIL 100 / REFUSED 6,830.

Still at its own first error after this rung — re-measured with
`crystal build --no-codegen` at the new HEAD, all eight unchanged from n37's
table: `coerce_factory_and_explicit_call` (`sp_box` with an SpRational — the
parked boxed-container model), `int_step_rational` (`Int64#+` with an SpRational
argument) and `poly_rational_arithmetic` (`Int64#/` likewise: a native operator
site whose NON-receiver operand is a rational, so the receiver-side SpRational
operators never apply and Ruby's Mixed coercion is missing), `issue_2934`
(`numerator` on `(Int64 | SpRational)` — the parked emitted-union-member gap),
`issue_3233` (`SpRational#clamp`), `rational_step` (`SpRational#step`),
`rational_div_family` (`can't use Int in unions yet` in a type annotation) and
`range_sum_empty_float_seed` (`Float64#+` with an SpValue argument).
`nilclass_bool_ops_conversions` keeps the parked Complex model.

