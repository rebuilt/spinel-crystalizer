# 2026-11-22 — n41: the Rational `quo`/`div`/`round`/`truncate` family

## Question

`test_rational_div_family` (BUILDFAIL) is the only program that reaches the
gated `SpRational` struct's own `quo`/`div` signatures, whose union parameter
`SpRational | Int` Crystal rejects outright. The n40 handoff names four pieces
and a +1 PASS. Do all four land, and does the `#{e.class}` rescue print need a
change at all (piece (d))?

## Experiment: hand-patch the emitted `.cr`, build, RUN

`bin/spinel --target crystal -S test/rational_div_family.rb > a.cr 2>/dev/null`
(absolute paths from `/tmp`; `-o` would merge the stderr banner and make Crystal
die on `unexpected token: "classes"`). Patch script `/tmp/exp/ratdiv/patch.py`;
`crystal build --no-codegen` for the type check, `--release` to run.

| step | result |
| --- | --- |
| as emitted | `can't use Int in unions yet, use a more specific type` at `def quo(o : SpRational \| Int)` |
| (a) `quo`/`div` split into `SpRational` + `Int` overloads | `expected argument #1 to 'SpRational#quo' to be Int or SpRational, not Float64` |
| (a′) + `Float` arms | `method SpRational#div must return Int64 but it is returning Float64` |
| (a″) arms spelled `Float64`, body `fdiv(o).floor` | **same** error — see the finding below |
| (b) `round_i` ends `.to_i64` | `method SpRational.round_i must return Int64 but it is returning Int32` → gone |
| (c) negative precision in `floor`/`ceil`/`truncate` | `crystal build --no-codegen` CLEAN |
| build `--release` + run | **byte-identical to `ruby test/rational_div_family.rb`** (all 27 lines, both `ZeroDivisionError:` lines included) |

### Finding: Crystal's `Float#floor` keeps its Float type

`(1.5).floor.class` is **Float64** in Crystal, not an integer (minimal repro in
`/tmp/exp/ratdiv/min.cr`, `m2.cr`: a `struct Mini` with
`def div(o : Float64) : Int64; (self / o).floor; end` fails the same way, and the
same def with an Int64 body compiles). So `div`'s Float arm needs
`fdiv(o).floor.to_i64` — floor to keep Ruby's toward-−∞ direction (`to_i64` alone
truncates toward zero, wrong for a negative quotient), `to_i64` to actually answer
an Integer. The handoff's `(self / o).floor` reading of the n40 note is not
enough; the note's own diagnosis (the `Float` alias widening to
`Float32 | Float64`, whose `floor` answers Int32) is one of two causes.

### Finding: piece (d) needs no change

`#{e.class}` on a rescued `DivisionByZeroError` already prints
`ZeroDivisionError`: the emitter routes the interpolation's class reader through
`sp_class_of_exc`, which maps the name (`SpClassName.new(n ==
"DivisionByZeroError" ? "ZeroDivisionError" : n)`), and the `rescue` operand is
mapped the same way. Confirmed by running the hand-patched program.

## Ruby answers measured (CRuby 4.0.9, `Rational(157, 2)`)

`truncate(-1) == 70`, `truncate(-2) == 0`, `floor(-1) == 70`, `ceil(-1) == 80`,
`round(-1) == 80`, `truncate(1) == (157/50)`; `(3/4).quo(0.5) == 1.5` (Float),
`(3/4).quo(2) == (3/8)`, `(7/2).div(1.5) == 2`; `quo(0)`/`div(0)` →
`ZeroDivisionError: divided by 0`.

So a NEGATIVE precision is the *place* to round to and Ruby answers the Integer
at that place; zero or positive answers a Rational. That makes `floor(nd)` and
`ceil(nd)` genuinely `Int64 | SpRational` (as `truncate`/`round` already were).
The shape to copy was `round`'s existing `if nd < 0` branch.

## Landed

Inside the `uses_rational`-gated `SpRational` struct only (`round_i`, `truncate`,
`floor`, `ceil`, `quo`, `div`) — the unconditional prelude and the
`uses_time_rational`-only spelling are untouched, so the manifest delta is the
`uses_rational` programs and not all 2,329.

* `quo` → three overloads (`SpRational`, `Int`, `Float64` → Float answer);
  `div` → three overloads, the `Float64` one `fdiv(o).floor.to_i64`.
* `round_i` answers `(((2 * n + d) // (2 * d)) * s).to_i64`.
* `truncate`/`floor`/`ceil` take the negative-precision branch (scale by
  `pow10(-nd)`, answer the Integer at that place); `floor`/`ceil` return type
  widens to `Int64 | SpRational`.

## Proof

* Emitted `.cr` after the C change is **byte-identical to the hand-patched file
  that was run byte-identical to CRuby** (`diff -u` clean).
* Manifest delta **exactly 20 programs** — the whole `uses_rational` set, which
  is the no-regression set n40 named. All 20 run through the corpus harness:
  **15 PASS / 5 BUILDFAIL**, 0 DIFF, 0 regressions.
  `test_rational_div_family` BUILDFAIL→**PASS**; the 8 baselined PASSes hold; the
  6 forward steps already derived at n40 (`test_issue_3159`, `test_issue_3233`,
  `test_kernel_rational_string_zerodenom`, `test_poly_rational_arithmetic`,
  `test_rational_to_i_from_sum`, `test_typed_array_include_reopened_eq`) confirm.
* The five remaining BUILDFAILs are the parked models, each unchanged:
  `test_coerce_factory_and_explicit_call` and `test_range_sum_empty_float_seed`
  (boxed container), `test_issue_2934` (emitted-union member),
  `test_int_step_rational` and `test_rational_step` (the step/enumerator VALUE
  model — item 2).

## Not landed

`test_int_step_rational` still fails inside Crystal's own `steppable.cr:76`
(`self + (step - step)`), so the parked step-VALUE model, not an operator arm.
