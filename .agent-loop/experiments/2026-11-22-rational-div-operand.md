# 2026-11-22 — the Rational operator-operand seam: which `/` sites can `sp_div_any` claim?

Item 1 of the handoff: a native arithmetic operator whose NON-receiver operand
is an `SpRational` fails in Crystal at compile time (`Int64#/` takes an
`Int`), while Ruby answers the Mixed-number rule. The Rational bucket's own
first-error table (n38) named the members: `poly_rational_arithmetic`
(`expected argument #1 to 'Int64#/' … not SpRational`) and `int_step_rational`
(`expected argument #1 to 'Int64#+' … not SpRational`). This note measures both
and lands only the one that is an operator arm.

## Measurement 1 — the Ruby surface being reproduced (ruby 4.0.9)

```
1 + Rational(2,3)  -> (5/3)          1 / Rational(2,3) -> (3/2)
5 / 2r             -> (5/2)          6 / 2r            -> (3/1)   (reduced)
-7 / 2r            -> (-7/2)         1.0 / 2r          -> 0.5
2r / 1.0           -> 2.0            1 / 0r            -> ZeroDivisionError: divided by 0
1r / 0             -> ZeroDivisionError: divided by 0
1 / "s"            -> TypeError: String can't be coerced into Integer
1 / :a             -> TypeError: :a can't be coerced into Integer
1 / true           -> TypeError: true can't be coerced into Integer
1 / [1]            -> TypeError: Array can't be coerced into Integer
1 / {a: 1}         -> TypeError: Hash can't be coerced into Integer
1r / "s"           -> TypeError: String can't be coerced into Rational
1r / nil           -> TypeError: nil can't be coerced into Rational
1.0 / nil          -> TypeError: nil can't be coerced into Float
"s" / 1, nil / 1, :a / 1, [1] / [1], {a: 1} / 1
                   -> NoMethodError: undefined method '/' for an instance of
                      String / for nil / for an instance of Symbol / …
```

Three facts decided the helper's shape: (a) the Integer/Integer pair is Ruby's
**floor** division, and Crystal's `/` **truncates**, so `//` is required;
(b) a receiver with **no** `/` at all answers NoMethodError, one that has `/`
but cannot coerce answers the coercion TypeError — so the `sp_binop_knows`
table shared by `+`/`-`/`*` cannot be reused (it says a String or an Array
"knows" `/`, because it is keyed `op != "-"`); (c) the coercion message renders
nil as `nil`, a boolean as `true`/`false` and a Symbol as `:a`, but a String,
Array or Hash by CLASS name — which is exactly `sp_binop_arg_name`'s rule with
a `Rational` arm added.

## Measurement 2 — `test_int_step_rational` is NOT an operator arm

```
bin/spinel --target crystal -S test/int_step_rational.rb > step.cr   # 2>/dev/null
crystal build --no-codegen step.cr
```

The error sits **inside Crystal's stdlib**:

```
In .../crystal-1.19.1-lib/crystal/steppable.cr:76:29
 76 | StepIterator.new(self + (step - step), limit, step, exclusive: exclusive)
      ^
Error: expected argument #1 to 'Int64#+' to be Float32, Float64, Int128,
       Int16, Int32, Int64, … or UInt8, not SpRational
```

i.e. `self + (step - step)` inside `Int#step`'s own `StepIterator`
construction — Crystal's stdlib arithmetic, which no emitter operator arm can
reach. Claiming the `/` arm does not move it (it never
reaches `sp_div_any`; the failure is the stdlib's `steppable` arithmetic on a
Rational step). Its real subject is the **step VALUE** — `to_a`, `size`, `map`,
`sum`, `each_slice`, the self-returning block form and `Range#step` — the same
parked model as `test_int_step_blockless_enumerator` (n35/n900). Parked, with
that unblock named in `STATE.md`.

## Measurement 3 — the `%` / `**` operand seam is corpus-dead today

```
printf 'p 1 %% Rational(2,3)\n' > /tmp/opencode/n39/p4.rb
bin/spinel --target crystal -S p4.rb > p4.cr   &&   crystal build --no-codegen p4.cr
```

`1 % Rational(2,3)` emits a bare `p(1_i64 % sp_rat_v2(2_i64, 3_i64))` and Crystal
refuses it — a **latent BUILDFAIL**, because `%` is not in `cr_rat_binop`, so no
dispatch exists for it:

```
Error: expected argument #1 to 'Int64#%' to be Int, not SpRational
```

The union spelling (`s = [1, 2r][1]`-style, emitting `1_i64 % s` against
`Int64 | SpRational`) type-checks and answers the value probed exactly as CRuby
does, so nothing there needs landing either. And **no corpus program reaches
either form**: over the 9,159 programs, only three BUILDFAILs have a
`not SpRational` first error (`coerce_factory_and_explicit_call` = the parked
`sp_box` container model, `int_step_rational` = the step value, and
`poly_rational_arithmetic` = this item). Landing `%`/`**` now buys 0 PASS and
would widen the emitted surface, so it is recorded as a gap and not landed.

## Measurement 4 — the hand-patched proof

To `/tmp/opencode/n39/poly.cr` (the emitter's own output for the target) I added
the nine `sp_div_any` overloads and replaced the one call `a / b` with
`sp_div_any(a, b)`:

```
crystal build -o poly.bin poly.cr && ruby test/poly_rational_arithmetic.rb > ref.out
./poly.bin > got.out && diff -u ref.out got.out     # no output
```

Byte-identical to CRuby, exit 0, and identical to the pinned
`test/poly_rational_arithmetic.rb.expected`. The arm is therefore worth landing.

## Measurement 5 — the gate: which programs does the arm claim?

A POLY receiver alone is not a sufficient gate — every `sp_*_any` arm keyed on
it moved foreign programs (n670/n636). The analyzer also collapses a parameter
whose call sites disagree (`dv(5, 2)`, `dv(5, 2r)`) to POLY, so "may be a
Rational" is not answerable from the type. A pre-scan (`cr_scan_rat_params`)
marks `"scope@param"` for every user-method parameter a call site feeds a
`TY_RATIONAL`, and `cr_may_rational` asks the node's own type OR that set (through
the local's owner scope, since the read may sit in a block).

Result: `scripts/crystal_emission_manifest.sh generate` after the change moves
**exactly one** manifest row — `test_poly_rational_arithmetic` — so no other
program's `/` text moves at all. The 73-program `*rational*` subset through the
corpus harness moves exactly `test_poly_rational_arithmetic`
**BUILDFAIL→PASS** (the two other steps, `test_kernel_rational_string_zerodenom`
and `test_rational_to_i_from_sum`, are n38's already-credited gains that the
committed baseline does not carry yet); 0 PASS regressions, 0 new DIFF. Four
`test_promote_*rational*` files appeared in the subset list and are REFUSED —
they are excluded from the corpus (`scripts/crystal_corpus_list.sh` skips
`test/promote_*.rb`: output only defined under `--int-overflow=promote`), so
they are not corpus rows.

## Conclusion

Landed: `cr_scan_rat_params` + `cr_may_rational` (pre-scan), a `/` arm in
`cr_emit_binop_call` claimed only for a POLY/union receiver, a Rational-reachable
operand, no program-defined `/`, no SpValue node, no container/nil operand and
no `||`-receiver, and a gated `sp_div_any` prelude block (Int/Int through `//`
with Ruby's ZeroDivisionError text, Float pairs, the four Rational pairs, and a
dedicated catch-all answering Ruby's NoMethodError / coercion TypeError with a
`Rational` class name). +1 PASS, whole-program manifest delta = 1. `+`/`-`/`*`
keep their existing arms: they already work for a Rational receiver, and their
Rational-OPERAND sites are all either the boxed-container model or the step
value model, so they are not claimed here.
