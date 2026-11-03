# 2026-11-02 — `return` inside `ensure` (BUILDFAIL→PASS), and Crystal's else+ensure bug

Iteration 530. Frontier: STATE's item (2), the catch family's remainder,
`test_else_runs_ensure` — a program built to exercise every begin/rescue/else/
ensure combination. Its first build error was `can't return from ensure`.

## Measurement

Probes on Crystal 1.21.1 (each one a 10-line file in `/tmp`):

1. `begin begin raise "a" ensure raise E2.new end end` → the ensure's exception
   wins (`caught E2`), so raising from an ensure DOES replace a pending
   exception raised by the BODY.
2. the same with the raise in the `else` clause →
   `begin begin 1 rescue x else raise "a" ensure raise E2.new end end` answers
   `#<Exception:a>`, i.e. **the ensure's raise is discarded**.
3. and with no inner raise at all: `begin 1 rescue; else raise "x" end ensure
   puts "e" end` prints NOTHING — **Crystal does not run the ensure when the
   same begin's else raises**, where Ruby always does.

So the program needs two separate things: the ensure-return rewrite, and a
Ruby-faithful `else`+`ensure` shape.

## Change

**The ensure gets its own begin.** `cr_emit_rescue` now emits
`W (begin holding the ensure) -> I (the body with its rescue/else)` whenever the
clause set has both an `else` and an `ensure`. Probes 2 and 3 are then the
"plain body" case of probe 1: the else's exception leaves I and reaches W as a
body exception, so the ensure runs and its raise wins.

**The `return` rewrite.** `cr_ensure_returns_ok` walks the ensure subtree for
returns in the same scope (a nested def's return is its own) and accepts the
rewrite only when every one of them carries a value a scalar unbox can spell and
they all agree on it; otherwise the program keeps today's build error rather than
guess. A wrapper level `C` is added: C holds a `rescue __sp_er : SpEnsureReturn`
that answers the rewritten value, so the structure is C -> W -> I.
`cr_return_in_wrapped_ensure` (an ancestor walk against the ensure bodies
currently being emitted) marks the exact ReturnNodes to rewrite, and those emit
`raise SpEnsureReturn.new(<boxed value>)` — which also stops the rest of the
ensure body, as Ruby's return does. The class is emitted behind
`uses_ensure_return`. A Symbol value is unboxed with `.raw.as(Symbol)` because
Crystal 1.21 has no `String#to_sym` (and `sp_unbox_sym` carried that dead
conversion — it is never emitted by a passing program).

**`p x, $!`.** The canary's last line is `p value, $!`. The `$!` read asserted
`.not_nil!` for the SECOND and later arguments of a print call even though the
p/puts emission sets `nil_ok`: that call shape does not go through the flag-setting
path. The `$!` arm now also accepts a print-argument POSITION as nil-tolerant,
which is what Ruby prints (`nil`).

## Result

The program prints CRuby's fourteen lines byte-identically. The emission
manifest moves exactly four programs: the canary (BUILDFAIL→PASS) and
`test_begin_else_value`, `test_begin_rescue_else_clause`,
`test_rescue_return_with_ensure` (all baselined PASS, all still PASS).

A wider targeted subset of 176 programs (`test/*begin*.rb`, `*ensure*.rb`,
`*rescue*.rb`) re-measured: **1 BUILDFAIL→PASS, 0 regressions**, 44 PASS / 6
BUILDFAIL / 1 DIFF / 125 REFUSED.

Gate green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Counts at HEAD:
**PASS 1,474 / DIFF 85 (0 fixable) / BUILDFAIL 315 / REFUSED 7,283**.

RESIDUALS (gated, not silent): a `break`/`next`/`throw` inside the begin body of a
rewritten begin/ensure would skip the inline ensure (the rewrite keeps Crystal's
`ensure`, so this only applies to the C/W/I wrap, which is emitted only for
ensure-returns — those bodies are checked for returns only). A mixed-type set of
ensure returns, a bare `return` in an ensure, and a non-scalar ensure-return
value keep today's build error rather than a guess.
