# A literal nil step limit takes the lazy step form (1 BUILDFAIL→PASS)

Date: 2026-11-04 (iteration 664)
Item: `STATE.md` frontier (8), the BUILDFAIL frontier — the survey's singleton
`undefined method 'to_f' for Nil` (`test_step_nil_limit_boxed_recv`).

## First measurement

```sh
bin/spinel --target crystal test/step_nil_limit_boxed_recv.rb -S > p.cr
crystal build --release -o p.bin p.cr
# Error: undefined method 'to_f' for Nil   (in `(x..limit.to_f).step(by)`)
```

The poly/union `step` arm has two helper families: an EAGER one
(`sp_step2`, materializing an Array) and a LAZY one (`sp_step2_i`, a Crystal
Range iterator). `int_or_float.step(nil, 3)` has a literal `nil` LIMIT — Ruby's
endless step — but the arm chose the eager form (whose Float overload calls
`limit.to_f`) and, even when the lazy form is chosen, the Float overload did the
same `nil.to_f`.

## Change

* The poly `step` arm takes the lazy form whenever the LIMIT argument is a
  literal `nil` (`argc == 2 && argv[0]` is `NK_NilNode`), alongside the existing
  endless-source and later-`.next`ed reasons.
* `sp_step2_i`'s Int and Float overloads return the endless iterator
  (`(x..).step(by)` / `(x..Float64::INFINITY).step(by)`) when the limit is nil.
  (A `limit : Nil` overload does not win Crystal's overload resolution against
  the unrestricted one — measured — so the check is inside the body.)

## Validation

* `test_step_nil_limit_boxed_recv` is byte-identical to CRuby (7 lines, the
  `ArgumentError: step can't be 0` case included).
* Manifest delta is exactly 2 programs; both were emitted and run:
  the target **BUILDFAIL→PASS** and `test_boxed_endless_float_step` (already a
  baselined PASS) holding its PASS — **0 regressions**.
* Gate green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2).

Counts at HEAD: **PASS 1,574 expected / DIFF 32 / BUILDFAIL 279 expected /
REFUSED 7,272**. No inventory row (the target was a BUILDFAIL).

## Measured dead ends this iteration

* `test_const_defined_deferred_early` (`def Object.present(name)`) needs two
  coordinated pieces: the def emitted as a reopening of Crystal's `Object`
  (probed: `class Object; def self.present; end; end` compiles and
  `Object.present(:A)` resolves) AND `const_defined?(variable)`, which the
  desugar only folds for a literal symbol — a variable name needs a runtime
  constant table with per-position values. Not a one-rung fix.
* `p [1.0].map { |x| x.class }`: a `.class` in a NON-render position is
  deliberately refused (the SpClassName shim is a display value, wrong for
  `x.class == Float`); inside a block the render flag is 0 even when the block
  result is printed. 53 corpus programs share this refusal shape, so widening it
  is a rung of its own.
* `test_poly_string_count_object_count`: Crystal's own `String#count` cannot be
  called with zero arguments (stdlib compile error inside `string.cr`); the
  union's other arms need different arities — the per-kind dispatch model.
