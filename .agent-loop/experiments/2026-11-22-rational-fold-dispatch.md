# 2026-11-22 — the Rational fold dispatch: do the n36 exposures reach a fold?

Item 1 of the handoff, first bullet of what is left of the Rational bucket:
`sp_mul_any` / `sp_add_any` with a Rational operand. The handoff's instruction
was explicit: *measure how many of the 12 exposures reach a fold
(`inject`/`sum`) before taking it.*

## Measurement 1 — the first build error of each of n36's 12 exposures

Emitted at HEAD (`bin/spinel --target crystal -S test/<t>.rb > <t>.cr`, never
`-o`, never merged stderr), then `crystal build --no-codegen <t>.cr` (semantic
analysis only: it names the same first error as `--release` and is ~5x faster).

| program | first error |
| --- | --- |
| `coerce_factory_and_explicit_call` | `expected argument #1 to 'sp_box' to be (Bool \| Float64 \| …), … not SpRational` |
| `int_step_rational` | `expected argument #1 to 'Int64#+' … not SpRational` |
| `issue_2934` | `undefined method 'numerator' for Int64 (compile-time type is (Int64 \| SpRational))` |
| `issue_3159` | `undefined method 'zero' for SpRational.class` (Crystal's `Enumerable#sum` seeds with `T.zero`) |
| `issue_3233` | `undefined method 'clamp' for SpRational` |
| `kernel_rational_string_zerodenom` | `undefined method 'ascii_digit?' for Char` — **a bug in n36's own String-parse helper** |
| `poly_rational_arithmetic` | `expected argument #1 to 'Int64#/' … not SpRational` |
| `range_sum_empty_float_seed` | `expected argument #1 to 'Float64#+' … not SpValue` |
| `rational_div_family` | `can't use Int in unions yet, use a more specific type` |
| `rational_step` | `undefined method 'step' for SpRational` |
| `rational_to_i_from_sum` | `undefined method 'zero' for SpRational.class` |
| `typed_array_include_reopened_eq` | `undefined constant Rational` |

**Answer: none of the 12 reaches the fold as its first error.** The fold arm is
not what unblocks the exposures; each of the twelve has its own, different,
concrete seam (the table is the frontier list for the next turns).

## Measurement 2 — what the fold arm does fix

`test/issue_3308_mixed_fold_seed`, n36's one REFUSED→DIFF. `coeffs.inject(0)`
types the accumulator `Int64`, so the emitted
`sp_add_any((sp_mul_any(acc, x)), c)` selects, for the `x = SpRational`
instantiation, the `sp_mul_any(x, y)` catch-all and the program dies:

```
Unhandled exception: undefined method '*' for an instance of Integer (NoMethodError)
  from i3308.cr:1896:3 in 'sp_mul_any'
```

so the run prints one line where CRuby prints five (the DIFF).

## Fix and result

`sp_add_any` / `sp_mul_any` / `sp_sub_any` gain the SpRational overload set —
`(SpRational, Int)`, `(Int, SpRational)`, `(SpRational, Float)`,
`(Float, SpRational)`, `(SpRational, SpRational)` — each delegating to
`SpRational`'s own Mixed-number operators, so a Rational times/plus an Integer
answers a Rational and either operand with a Float answers Ruby's Float. The
block is emitted under `uses_rational` **beside** the existing
`uses_add_any`/`uses_mul_any`/`uses_sub_any` gate, so a program that folds but
never mentions a Rational re-emits byte-identically and the manifest delta
stays inside the Rational family.

`crystal_emission_manifest.sh generate` at the changed HEAD: 2,329 emitted /
6,830 refused (unchanged counts) with a delta of **exactly 5 rows** —
`test_issue_3308_mixed_fold_seed` plus the four exposures that set both flags
(`test_int_step_rational`, `test_issue_2934`, `test_poly_rational_arithmetic`,
`test_rational_step`). A 5-program corpus run:

```
PASS 1  BUILDFAIL 4
```

the target **DIFF→PASS byte-identical to CRuby** (all five expected lines, where
before it died after line 1 with `undefined method '*' for an instance of
Integer`), the four exposures unchanged at their own first error, 0 PASS lost, 0
new DIFF. Gate green (agree=130 refuse=17 diverge=0, inventory 34 rows,
`--check` PASS), and the inventory row n36 owed is no longer owed.

## Measured for the next turn

* `Char#ascii_digit?` does not exist in this Crystal (probed: `Char#digit?`
  also does not; `Char#ascii_number?` answers `true` for `"7"[0]`), so n36's
  String-parse helper — four sites at `src/codegen_crystal.c:58600`, `:58609`,
  `:58623`, `:58642` — makes **every** Rational-from-String parse a build error.
* `Enumerable#sum`'s `T.zero` seed needs a `SpRational.self.zero`; check the
  empty-array answer first, because Ruby's `[].sum` is the Integer `0` while
  Crystal's `Array(T)#sum` returns `T.zero`.
