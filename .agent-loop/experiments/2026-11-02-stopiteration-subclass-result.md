# 2026-11-02 — a StopIteration subclass attaches to the synthetic class (BUILDFAIL→PASS)

Iteration 531. Frontier: the singleton BUILDFAIL tail. `test_else_runs_ensure`
(iteration 530) closed the last first-error `can't return from ensure` in the
corpus run, and the ensure rewrite's residual gates (bare return, mixed types,
non-scalar value) are unreachable in the corpus — measured by grepping the run's
build logs, which name exactly one program for that error. So the next item was
picked from the survey's singleton list.

## Measurement

    $ bin/spinel --target crystal test/exception_subclass_result_slot.rb -S
    class StopIteration < Exception      # the runtime's synthetic class (CR_RUNTIME)
    ...
    class BoundedStop < Exception        # the PROGRAM's subclass
    ...
      p e.result                         # Error: undefined method 'result' for StopIteration

Two separate misses: a program class whose Ruby parent is a BUILTIN gets the
superclass `Exception` (so `rescue StopIteration` and the parent's accessors are
lost), and the synthetic StopIteration carries no `result` at all (Ruby's
`StopIteration#result` is nil for a raised StopIteration).

## Change

1. `cr_exception_superclass` consults the class's Ruby parent name for the one
   builtin the BACKEND itself defines: `class S < StopIteration` now spells
   `< StopIteration` (the runtime's synthetic class) instead of losing the
   relationship to `Exception`. Every other builtin parent keeps `Exception` —
   that base is what carries the message constructor.
2. A new `uses_stop_iter_result` flag (set by a pre-pass over the class table
   when any class Ruby-parents StopIteration) emits a REOPEN of the synthetic
   class with Ruby's accessor and a constructor the subclass can reach:
   `getter result : SpValue?` plus `initialize(msg = "iteration reached an
   end", @result = nil)`. It is a conditional block, so no other program's
   runtime text moves (the CR_RUNTIME block in `src/crystal_runtime.h` is
   emitted unconditionally and editing it would re-emit all 1,876 programs).

## Result

The program prints CRuby's `nil` / `true` exactly. Emission manifest delta:
exactly that one program. Over the 18-program exception-subclass /
`.result` subset: **1 BUILDFAIL→PASS, 0 regressions** (6 PASS, 12 REFUSED).

Gate green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Counts at HEAD:
**PASS 1,475 / DIFF 85 (0 fixable) / BUILDFAIL 314 / REFUSED 7,283**.
