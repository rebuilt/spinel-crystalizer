# A maybe-nil method call asserts at an ARITHMETIC operand; a loop tail answers nil (1 BUILDFAIL→PASS)

Date: 2026-11-05 (iteration 672)
Item: `STATE.md` frontier (9), the BUILDFAIL frontier — the survey's
`undefined method '+' for Nil` (`test_while_tail_return_type`).

## First measurement

`def count_up(x); until false; return x * 2 if x > 3; x += 1; end; end` then
`puts count_up(1) + 10`: Ruby answers 18, and the emitted
`count_up(1_i64) + 10_i64` failed with `undefined method '+' for Nil
(compile-time type is (Int64 | Nil))` — Crystal types a loop tail `T | Nil`
(the normal `while`/`until` exit answers nil), while the analyzer's shared-handle
tail walk said the tail answers no nil, so nothing asserted.

Two probes pinned the two halves:

```ruby
def f(x) = x > 0 ? 1 : nil ; p f(1) + 1   # emitted f(1).not_nil! + 1  (works)
def g(x); until false; return x*2 if x>3; x += 1; end; end ; p g(1) + 10
                                          # emitted g(1) + 10          (no assert)
```

So (a) a maybe-nil user-method CALL was not asserted at a BINOP operand at all
(`cr_emit_operand_nn` only knew ivars, nilable locals, `pop`/`shift` and a
valued break), and (b) the loop-tail case was not recognised as maybe-nil.

## Change

* `cr_emit_operand_nn` is split (`cr_emit_operand_nn_cmp(..., cmp)`, the old
  name kept as the `cmp = 0` wrapper) and its last resort is
  `cr_call_may_nil(g, id)` — a user method whose tail may answer nil asserts at
  an arithmetic operand, exactly where Ruby raises NoMethodError. A COMPARISON
  keeps the union (`x == nil` is legal; the comparison branch already emits
  through `cr_emit_operand` with `nil_ok`).
* `cr_call_may_nil`: a callee whose body TAIL is a `while`/`until` node now
  answers maybe-nil (its normal exit is nil; a `break` value is the only other
  answer), which is sound and conservative.

## Validation

* `test_while_tail_return_type` is byte-identical to CRuby (`HIT`, `18`, `nil`,
  `"s"`, `"s"`).
* Manifest delta 44 programs (the operand assert is broad); all were emitted and
  run: exactly one transition — `test_while_tail_return_type`
  **BUILDFAIL→PASS** — and **0 PASS regressions** (the rest hold their
  PASS/EXITDIFF/REFUSED statuses).
* Gate green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2).

Counts at HEAD: **PASS 1,580 expected / DIFF 32 / EXITDIFF 2 / BUILDFAIL 277
expected / REFUSED 7,268**. No inventory row (the target was a BUILDFAIL).
