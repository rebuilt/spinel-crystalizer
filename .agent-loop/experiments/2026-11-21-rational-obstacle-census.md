# 2026-11-21 — the Rational obstacle census (probe n35)

Hypothesis (from `STATE.md`'s `## NEXT` at n35): the ~45 corpus programs refused
over Rational are blocked on (a) one obstacle name, `method 'Rational' is not in
the Crystal subset`, and (b) the CRuby `TypeError` text `can't convert nil into
Rational`, which the backend has no gate to emit. Land `Kernel#Rational` and they
turn PASS.

Measured at HEAD `d00dc9560` with the current toolchain. No source change: the
tree is byte-identical to HEAD.

## The TypeError premise is wrong at the emission level

    $ printf 'raise TypeError, "nope"\n' > /tmp/p.rb
    $ bin/spinel --target crystal -S /tmp/p.rb | grep -c 'class TypeError'
    1

The exception-name gate already declares the class on demand (iteration 519's
`SpNamedError` line carries Ruby's name; iteration 495's `TypeError` refusals
rendered CRuby's texts). What is NOT there is a `TypeError` VALUE whose message
matches a conversion error's exact text — the n32 finding
(`experiments/2026-11-21-typeerror-value-names.md`) — so a conversion TypeError
still has to be spelled with its message at the raise site, not assumed free.

## The obstacle is two names, not one

`a Rational literal` comes from `cr_kind_why` (`src/codegen_crystal.c:17422`),
`case NK_RationalNode:` at line 17435; `method 'Rational' is not in the Crystal
subset` from the method-allowlist arm (`src/codegen_crystal.c:43314`). The two
are reached by different paths: an integer-sourced literal (`x = 1r`) keeps the
`NK_RationalNode` node and is refused by the first, while `Rational(3)` — written
as a call, or produced by the analyzer's lowering of a float-sourced literal — is
refused by the second.

    $ printf 'x = 1r\np x.class\n' > /tmp/p.rb && bin/spinel --target crystal -S /tmp/p.rb
    spinel: /tmp/p.rb:1: a Rational literal (1 total outside the subset)

## Census (reproducible)

    for f in $(grep -ln "Rational\|\.to_r\|rationalize" test/*.rb); do
      n=$(bin/spinel --target crystal -S "$f" 2>&1 >/dev/null | grep -ci rational)
      [ "$n" -gt 0 ] && echo "$f"
    done | while read -r f; do
      SPINEL_CRYSTAL_WHYS=1 bin/spinel --target crystal -S "$f" 2>&1 >/dev/null \
        | sed -n 's/^spinel-crystal-why: //p' | sort -u | ...
    done

235 `test/*.rb` mention `Rational`/`.to_r`/`rationalize`; **114** refuse on an
obstacle whose name mentions Rational; **44** refuse ONLY on Rational-named
obstacles:

| sole obstacle set | n |
| --- | --- |
| `method 'Rational' is not in the Crystal subset` | 32 |
| `a Rational literal` + `method 'Rational' …` | 5 |
| `a Rational literal` | 5 |
| `Time.at … (a keyword/in: offset, a Rational, or a non-literal unit)` | 1 |
| `method 'rationalize' is not in the Crystal subset` | 1 |

n34's log-based count for the method-name obstacle was 31; counting emissions
over `test/*.rb` with the current binary gives 32 whose only obstacle is that name
and 37 that carry it (the corpus list is drawn from `test/` and need not be the
same set). The direct count is what the item is sized on, since it is reproducible
without a run directory.

CRuby's answers above were re-probed against the oracle (ruby 4.0.9) in the same
turn: `Rational(1,-2)` is `(-1/2)`, `Rational(0,5)` is `(0/1)`, `Rational(3)` is
`(3/1)`, `Rational(0.1)` is `(3602879701896397/36028797018963968)`,
`Rational("  -5/2 ")` is `(-5/2)`, `Rational("2.5")` is `(5/2)`, `1r` is `(1/1)`,
`1.5r` is `(3/2)`, `Rational("x")` is `ArgumentError: invalid value for convert():
"x"` and `Rational(1,0)` is `ZeroDivisionError: divided by 0`.

- **37** carry the method-name obstacle: `bigrational_integer_surface`,
  `boxed_rational_abs2`, `coerce_factory_and_explicit_call`,
  `float_rational_arith`, `int_case_eq_rational`, `issue_2918`, `issue_2934`,
  `issue_3057`, `issue_3159`, `issue_3186`, `issue_3220`, `issue_3233`,
  `issue_3308_mixed_fold_seed`, `kernel_rational_string_zerodenom`,
  `nil_to_r_rational`, `poly_recv_user_operator_arg`, `promote_bigrational_to_i`,
  `rational_cmp_float_hash`, `rational_ctor_exact`, `rational_div_family`,
  `rational_eq_poly_operand`, `rational_from_sum_rounding`, `rational_i_to_complex`,
  `rational_named_division_boxed`, `rational_predicates_boxed`,
  `rational_predicates_boxed_user_dispatch`, `rational_reduce_wide_and_min`,
  `rational_step`, `rational_to_i_from_sum`, `reduce_nil_seed`,
  `time_fractional_seconds`, `time_plus_rational`.
- **10** carry the literal obstacle: `int_step_rational`, `poly_rational_arithmetic`,
  `promote_rational_step_computed`, `range_cover_poly_rational`,
  `range_rational_end_walk`, `rational_nil_components`, `string_format_scalar_operands`,
  `time_new_fractional_sec_long`, `typed_array_include_rational_reopen_float`,
  `typed_array_include_reopened_eq`.
- The remaining two are separate named obstacles (`test/issue_3224` asks
  `rationalize`; `test/time_at_zone_argument` asks `Time.at` with a Rational), so
  they are not this rung's work even though the name matches.

## Conclusion

The item is ONE value plus TWO emission seams, not one call arm:

1. a `SpRational` value with Ruby's normalisation, renderings and operators. The
   gated one `Time#to_r`/`#subsec` already emits (`uses_time_rational`) is the
   natural home: it is small, already byte-checked against CRuby for the rendering
   form `(n/d)`, and gated so an unrelated program pays nothing.
2. the `Kernel#Rational(...)` call arm (37 programs) — argument kinds Integer,
   Float, String, Rational; every kind the value cannot carry is refused BY NAME,
   never a placeholder.
3. the `NK_RationalNode` literal arm (10 programs) — the value is already known
   (Prism gives exact num/den), so it emits `sp_rat_make(num, den)` directly.
4. the method-allowlist (`src/codegen_crystal.c:43314`) must let a Rational
   receiver reach its own surface (`to_s inspect to_r numerator denominator to_f
   to_i to_int truncate floor ceil round abs abs2 zero? eql? == <=> < <= > >= + -
   * / quo fdiv div -@`) through a `cr_rational_operator`-style exception clause,
   in the style of the existing `sample`/`cr_spstr_mutator` clauses.

44 programs is the upper bound on the gain; the programs whose names say
`promote_*`, `boxed_*`, `poly_*`, `*_reopen*` each sit on another representation
rung too, so the honest expectation is a fraction of 44 with the rest moving to
their next seam (a REFUSED→BUILDFAIL is an allowed outcome, a new DIFF is not
without an inventory row).
