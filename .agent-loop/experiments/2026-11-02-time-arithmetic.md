# 2026-11-02 — Time arithmetic (`+`/`-`) with Ruby's exact-number operand (+1 PASS)

Iteration 494. Frontier item: the exposure left by iteration 492's `between?`
rung — `test/time_operand_type_errors.rb`, whose first seam was `Time + Time`.

## Measurements

The program's remaining blocker after `between?`/`clamp` were covered:

    p(t + t)          # TypeError
    p((t + 60).to_i - t.to_i)   # 60
    p((u - t).to_i)             # 86400

Ruby's rules, probed directly:

    t + t      -> TypeError: time + time?
    t + "x"    -> TypeError: can't convert String into an exact number
    u - t      -> 86400.0            (Float seconds between the instants)
    t + 60     -> Time sixty seconds later
    t - 1.5    -> Time 1.5 s earlier (the fraction is kept)
    t.between?(1, 2) / t.clamp(1, 2) -> ArgumentError: comparison of Time with 1 failed

Crystal's `Time#+` takes only a `Time::Span` and defines no `Time + Time`, so
every shape was a build error. (`between?`/`clamp` with non-Time bounds already
work: iteration 492/493's helpers compare through `sp_cmp_any`, which renders
exactly Ruby's `comparison of Time with 1 failed`.)

## Change

An arm for `+`/`-` with a `TY_TIME` receiver and one argument, before the
existing Time comparison arm, dispatching on the operand's STATIC kind so each
helper keeps a concrete return type (a union would break `(u - t).to_i`, which
Ruby answers as an Integer):

| operands | emitted | behaviour |
|----------|---------|-----------|
| Time + Time | `sp_time_add_time` | raises TypeError `time + time?` |
| Time ± Int/Float | `sp_time_add_num` / `sp_time_sub_num` | `x ± y.seconds` |
| Time − Time | `sp_time_diff` | `(x - y).total_seconds` (Float64) |
| Time ± other definite kind | `sp_time_arith_bad` | TypeError `can't convert <class> into an exact number` |

POLY/unknown operands keep the old path (a runtime dispatch would have to answer
a `Float64 | Time` union, which the typed uses cannot carry). The helpers are
gated (`uses_time_arith`) and pull in `class TypeError < Exception` through the
existing `uses_class_render_type_error` flag.

## Result

`test_time_operand_type_errors` REFUSED→**PASS** (byte-identical on all 6
lines). Manifest delta is exactly two programs: that one and
`test_time_to_f_nanosecond_count`, whose emitted Time-arithmetic fragment changed
but which stays BUILDFAIL on a pre-existing unrelated seam (`undefined constant
NoMethodError` in its `to_f` conversion helper). Subset: 1 PASS, 1 BUILDFAIL, no
DIFF, no regression.

Gate green (`JOBS=12`: build, refusal gate, emission manifest regenerated with
exactly those two rows, DIFF inventory unchanged, ledger agree=107 refuse=19
diverge=2).

Expected at HEAD: **PASS 1,442**, DIFF **90**, BUILDFAIL **317**, REFUSED
**7,308**.
