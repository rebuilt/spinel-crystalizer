# Reopened-builtin methods lifted to helpers

Iteration 644 (2026-11-04), M3 item: `test_yield_receiver_builtin_reopened`,
the reopened-builtin dispatch model measured in iteration 643.

## Hypothesis

A literal-bodied method of a reopened `Integer`/`Float` must not be re-opened in
place: `Int#abs` overrides the method Crystal's own stdlib calls
(`self >> count.abs`, a build error), and Crystal's unary minus bypasses a
reopened no-arg `-` entirely (measured: `p(-5)` stays -5 with the def present).
Lifting such methods into top-level helpers and routing their calls keeps both
the user's answer and the stdlib intact.

## Commands and probes

```
bin/spinel --target crystal test/yield_receiver_builtin_reopened.rb -S > p.cr
crystal build --release -o p.bin p.cr; ./p.bin > got.out
ruby test/yield_receiver_builtin_reopened.rb > ref.out; diff -u ref.out got.out
```

The hand-patch of iteration 643 established the three pieces; this iteration
integrates them.

## Change

- `cr_literal_body()` recognises a method whose body is a single literal;
  `cr_reopen_literal_method()` finds a literal-bodied zero-parameter instance
  method of a reopened `Integer`/`Float`.
- In the class body, such a method named `abs`, `itself`, `-@` or `magnitude`
  is NOT emitted into the struct; `cr_reopen_emit_helper()` records a top-level
  helper instead (an overload per builtin class answering its literal, plus
  Ruby's fallback: identity for `itself`, `abs` for `abs`/`magnitude`, unary
  minus for `-@`).
- A zero-argument call to one of those names routes to the helper (the `-@`
  routing sits in the unary-operator arm, where the operator form is emitted),
  so the receiver is evaluated once.
- The helpers are flushed at the end of the program (top-level methods may be
  defined after their uses).

## Result

The target is byte-identical to CRuby. Manifest delta is exactly that program
(HASH-only); the one-program corpus run is PASS (was BUILDFAIL), **0
regressions**. Gate green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2).
Expected at HEAD **PASS 1,554 / DIFF 37 / BUILDFAIL 291**.
