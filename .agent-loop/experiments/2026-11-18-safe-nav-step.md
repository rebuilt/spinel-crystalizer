# A safe-navigated `Integer#step` keeps Ruby's nil (iteration 33, Item G slice 3)

## Hypothesis

`n&.step(3) { |i| … }` on `n : Int64?` emits `n.step(to: 3_i64)`, which Crystal
rejects (`undefined method 'step' for Nil`). Ruby's `&.` answers nil, runs no
block and does not evaluate the arguments.

## Probe against CRuby 4.0.9 (`ruby 4.0.9`)

```ruby
def s; puts "arg"; 3; end
def d(n); r = n&.step(s) { |i| puts "blk" }; p r; end
def f(n); p(n&.step(s)); end
def g(n); p(n&.step); end
def h(n); r = n&.step(nil) { |i| p i }; p r; end
def i(n); p(n&.step(nil, by: 2)); end
```

Answers on a nil receiver: `nil` for every shape, and `"arg"` is printed only
for the non-nil call — the arguments are NOT evaluated. On a non-nil receiver
every shape keeps its normal answer (`d(1)` → 1, the block runs).

## Measurement of the emitted file

Hand-patching the emitted `/tmp/exp/stepnav/b.cr` to
`n.try { |__v| __v.step(to: 3_i64) do |i| … end }` builds and is byte-identical
to CRuby, so `try` (the receiver is nilable) is the exact rewrite.

## What the corpus can use

Of the seven `&.step` programs, only `test_step_stmt_receiver_before_begin_arg`
reaches emission; the other six
(`test_safe_nav_step_skips_args_on_nil`, `test_safe_nav_block_calls`,
`test_safe_nav_iter_stmt`, `test_safe_nav_poly_builtin_surface`,
`test_step_unknown_keyword_raises`, `test_send_dispatch_review`) refuse at an
unrelated construct first (a numbered block parameter, `**hv` keyword splat, a
keyword-argument hash in a positional position, a compiler-synthesized helper
call). So the POLY/UNKNOWN `step` arms (`sp_step0`, `sp_step1_i`, `sp_step2_i`)
were left untouched: their safe-nav wrap would move no corpus program, and each
arm's answer shape (an Iterator/Array, not the receiver) is a separate rung.

## Landed

`cr_emit_numeric_step` factors the numeric `step` spellings (the descending
blockless `step(limit)`, the non-numeric-`by:` ArgumentError helper, and the
`tap`-wrapped value form) out of `cr_emit_call_special` and takes an optional
already-bound receiver spelling. The `step` arm wraps a safe-navigated
Int/Float call as `(<recv>).try { |t| … }` with the receiver emitted nil-tolerantly
(`g->nil_ok = 1`), so a nil receiver answers nil and neither argument nor block
runs.

Result: `test_step_stmt_receiver_before_begin_arg` BUILDFAIL -> PASS
(byte-identical to CRuby); manifest delta exactly that program; a 112-program
`.step`-named subset reports 27 PASS / 1 BUILDFAIL / 84 REFUSED with 0 PASS
regressions against the baseline (`test_srange_step_enum_roots` was already
BUILDFAIL there); gate green (agree=122 refuse=17 diverge=0).

## Residual (parked)

A safe-navigated `step` on a POLY receiver still emits the poly helper directly
(`sp_step2_i(nil, …)` raises `undefined method 'step' for Nil` on a nil
receiver). No corpus program reaches it (all six refuse earlier); the unblock is
the same `try` wrap in each poly arm plus that arm's own answer-shape rung.
