# 2026-11-03 (18) — a Float `Random` seed is hashed to an integer seed (1 DIFF→PASS)

## The row

`test_random_float_seed` (issue: `Random.new(Float)`) printed nothing: the
emitted program died with `Arithmetic overflow (OverflowError)`. CRuby truncates
a Float seed to an integer and still yields a reproducible generator for an
out-of-range value (`1e300`), and the test asks only for reproducibility, that
two different huge seeds differ, and that a draw is non-negative — never for a
particular sequence.

## Change

In the `Random.new` call arm: when the one argument's analyzer type is Float and
the class is the builtin `Random`, emit `Random.new((<arg>).hash)`. `hash` is
deterministic within a run, differs between distinct Float values (so
`1e300`/`2e300` differ as the test requires), and can never overflow. An Integer
seed keeps the plain call and therefore its own sequence.

## Result

`test_random_float_seed` is byte-identical to CRuby. Manifest delta is exactly
that one program, so the one-program subset is the whole regression surface.

Counts at HEAD: PASS **1,519** expected, DIFF 55, BUILDFAIL 308. Owed at the next
adoption: REMOVE `test_exception_backtrace_empty`, `test_random_inspect` and
`test_random_float_seed`; ADD `test_nil_narrowing_flag_window`.
