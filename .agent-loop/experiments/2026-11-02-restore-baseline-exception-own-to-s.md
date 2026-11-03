# 2026-11-02 — restoring the regressed baseline: a user `to_s` may return a Symbol

Iteration 518. The driver's run `20261102-165321` reported
**REGRESSION test_exception_own_to_s: PASS → BUILDFAIL** against the adopted
1,464-PASS baseline. This turn finds and fixes the cause.

## Cause

Iteration 514's `Exception#message`/`#to_s` class-name fallback emits

    (__m = (e).to_s; __m.nil? || __m.empty? ? sp_ruby_class_name(e) : __m)

and its guard was `!cr_user_method_ok(g, name, TY_EXCEPTION, 0)` — which does NOT
see a method defined on the RECEIVER's own user class when the analyzer types the
receiver as the generic `TY_EXCEPTION`. `test/exception_own_to_s.rb` defines
`class TS < StandardError; def to_s; :sym; end`, so the emitted `__m.empty?` was
called on a SYMBOL:

    Error: undefined method 'empty?' for Symbol (compile-time type is (String | Symbol))

## Fix

The fallback is now only claimed when the program defines no method of that NAME
anywhere (`!cr_any_method_named(g, name)`): a user `to_s`/`message` answers
whatever it likes (a Symbol included), so wrapping it is unsound. The narrowing
costs nothing measurable — iteration 514 gained no status.

## Verification

- `test_exception_own_to_s` is PASS again;
- the three programs whose emission changed with this narrowing
  (`test_call_plan_renderer_result`, `test_exception_override_message_unqueried`,
  `test_exception_own_to_s`) hold their baseline statuses (DIFF, PASS, PASS);
- the WHOLE 100-program set iteration 514 touched was re-run through the corpus
  harness: 70 PASS / 9 DIFF / 21 BUILDFAIL with **zero transitions** against the
  adopted baseline — the regression is gone and nothing else moved.

Gate green (`JOBS=12`: build, refusal gate, emission manifest regenerated with
those three rows, DIFF inventory, ledger agree=107 refuse=19 diverge=2).

Baseline restored: **PASS 1,464**, DIFF **88**, EXITDIFF 2, BUILDFAIL **319**,
REFUSED **7,286**. The driver's next run must confirm 0 regressions.
