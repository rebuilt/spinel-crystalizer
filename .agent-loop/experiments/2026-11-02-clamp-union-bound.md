# 2026-11-02 — `clamp` with a union/nil bound, and Ruby's comparison-error text (+1 PASS)

Iteration 493. Frontier item: the union-bound `clamp` seam left behind by
iteration 492's `between?` rung (`test_str_between_boxed_bound`, which moved
from REFUSED to BUILDFAIL there).

## What the program needs

`test/str_between_boxed_bound.rb` runs `"12".between?(...)` and `"12".clamp(...)`
with bounds whose static kind is a UNION (`int_or_str = ARGV.size > 0 ? "z" : 99`)
or nilable (`nil_or_str`), and prints every rescued message. Ruby's rules were
probed directly:

    "12".clamp("1", 99)   -> ArgumentError: comparison of String with 99 failed
    "12".clamp(99, "z")   -> ArgumentError: comparison of Integer with String failed
    "12".clamp("3", "1")  -> ArgumentError: min argument must be less than or
                             equal to max argument
    "12".clamp(nil, "1")  -> "1"        (a nil bound means "no bound")

So three things were missing: a clamp spelling that compares through Ruby's
`<=>` (Crystal's `Comparable#clamp` demands one comparable type, so a
`String | Int64` bound does not compile), the min-versus-max range check ahead of
the value compares, and Ruby's comparison-error TEXT — which was wrong even in
the `sp_cmp_user` helper the sort/`between?` paths already use:

    Ruby's cmp_failed: "comparison of <class of x> with <?> failed" where <?> is
    the INSPECT of the right operand for the immediate kinds (Integer -> 99,
    Float -> 1.5, Symbol -> :sym) and its CLASS NAME for everything else
    (String -> String).

`sp_cmp_user` printed the class name for both sides, so the program's first two
lines would have diverged the moment it compiled.

## Change

1. `sp_cmp_user` renders the right operand by Ruby's rule (immediate kinds by
   value, others by class name).
2. New gated `sp_clamp_any(x, lo, hi)`: min-versus-max check first (raising
   either the comparison error or `min argument must be less than or equal to
   max argument`), then the value compares against each PRESENT bound, answering
   the value otherwise — all through `sp_cmp_any`, so the run-time kinds decide.
   The arm fires for an Integer/Float/String/Time receiver or a user class
   defining `<=>`, and takes every two-bound clamp that the all-String arm did
   not claim.
3. `sp_clamp_str` (the all-String arm) now takes `String?` bounds, because the
   analyzer types a nilable String bound as TY_STRING — the arm fired and Crystal
   rejected `nil_or_str` against `String`. Its logic gained Ruby's nil-bound
   rule for the same reason.

## Result

`test_str_between_boxed_bound` REFUSED→**PASS** (byte-identical on all 8 lines,
messages included). Manifest delta is 34 programs: that gain plus 33 programs
whose emitted helper text changed (23 baselined PASSes, 4 of iteration 492's
gains, 4 pre-existing BUILDFAILs and 1 pre-existing DIFF). The whole 34-program
subset was re-run through the corpus harness: **28 PASS** (23 held + 5 gains),
5 BUILDFAIL (unchanged or older exposures), 1 DIFF (unchanged) — no regression.

Gate green (`JOBS=12`: build, refusal gate, emission manifest regenerated with
exactly those 34 rows, DIFF inventory unchanged, ledger agree=107 refuse=19
diverge=2).

Expected at HEAD: **PASS 1,441**, DIFF **90**, BUILDFAIL **317**, REFUSED
**7,309**.
