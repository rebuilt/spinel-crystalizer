# Phase n6b — the clock-id dispatch (2026-11-20)

Item: `Process.clock_gettime` / `Process.clock_getres` and the `Process::CLOCK_*`
constants, the rung phase n6 measured and pruned (it folded the ids to Ruby's
numbers and left the call, so the emitted program could not build).

## Hypothesis

Ruby's clock call can be translated by (a) folding `Process::CLOCK_*` to the
platform's integer id and (b) emitting a helper that asks the kernel and scales
the timespec into Ruby's unit, because Crystal gives the emitter nothing to call.

## Probes

1. **Crystal has nothing to call.** Crystal 1.19.1:

   ```
   $ printf 'p Process.clock_gettime(1)\n' > chk2.cr && crystal build chk2.cr
   Error: undefined method 'clock_gettime' for Process.class
   $ printf 'p Time::Clock::MONOTONIC\n' > chk3.cr && crystal build chk3.cr
   Error: undefined constant Time::Clock
   ```

   (also with `require "process"`). Phase n6's note said Crystal's
   `clock_gettime` "takes a `Time::Clock`" — that is wrong for this Crystal, so
   the emitter's verbatim pass-through was a guaranteed build error, not a
   type mismatch. A helper is required.

2. **`LibC` already binds half of it.**
   `lib_c/x86_64-linux-gnu/c/time.cr:40` has
   `fun clock_gettime(clock_id : ClockidT, tp : Timespec*) : Int`; re-declaring
   it is a hard error (`fun redefinition with different signature`). `clock_getres`
   is bound nowhere, so the gated block declares only that one:

   ```crystal
   lib LibC
     fun clock_getres(clock_id : ClockidT, tp : Timespec*) : Int
   end
   ```

   `LibC::Timespec` is `{tv_sec : TimeT, tv_nsec : Long}`.

3. **CRuby 4.0.9's clock ids** (x86_64-linux, `p Process::CLOCK_*`):
   REALTIME 0, MONOTONIC 1, PROCESS_CPUTIME_ID 2, THREAD_CPUTIME_ID 3,
   MONOTONIC_RAW 4, REALTIME_COARSE 5, MONOTONIC_COARSE 6, BOOTTIME 7,
   REALTIME_ALARM 8, BOOTTIME_ALARM 9, TAI 11 (no 10).

4. **CRuby's unit surface** (measured, `p …` / class only): the omitted unit is
   `:float_second` (Float); `:second`/`:millisecond`/`:microsecond`/`:nanosecond`
   answer Integer; `:float_second`/`:float_millisecond`/`:float_microsecond`
   answer Float. `clock_getres(:CLOCK_REALTIME)` is `1.0e-09`, with
   `:second`, `:millisecond` and `:microsecond` all `0` and `:nanosecond` `1`.

5. **CRuby's error texts**:

   ```
   clock_gettime(:CLOCK_MONOTONIC, :bogus)      -> ArgumentError: unexpected unit: bogus
   clock_gettime(:CLOCK_MONOTONIC, "nanosecond")-> ArgumentError: unexpected unit: nanosecond
   clock_gettime(:CLOCK_MONOTONIC, 1)           -> ArgumentError: unexpected unit: 1
   clock_gettime("CLOCK_MONOTONIC")             -> TypeError: no implicit conversion of String into Integer
   clock_gettime(nil)                           -> TypeError: no implicit conversion from nil to integer
   clock_gettime(100)                           -> Errno::EINVAL: Invalid argument - clock_gettime(100)
   clock_getres(100)                            -> Errno::EINVAL: Invalid argument - clock_getres(100)
   clock_gettime(:CLOCK_NOPE)                   -> Errno::EINVAL: Invalid argument - clock_gettime(:CLOCK_NOPE)
   clock_gettime(1.5)                           -> 150145.456421856   (NUM2INT truncates)
   ```

   Ruby converts the CLOCK first and the UNIT second, so the emitter checks them
   in that order.

6. **Float spelling of the unit conversion.** CRuby scales the seconds field and
   adds the scaled nanoseconds; the helper divides the nanosecond total. On six
   fixed `(sec, nsec)` pairs (including `1_764_000_123, 123_456_789` and
   `1, 999_999_999`) the two formulas give bit-identical doubles for the second,
   millisecond and microsecond scales. Integer units floor the total where CRuby
   truncates the field; the clocks read here are never negative, so the two
   agree (a pre-1970 `CLOCK_REALTIME` would be the only difference).

7. **Static type of the answer.** Emitting one `(Int64 | Float64)` helper would
   put a union under every `.class`, `> 0` and arithmetic use. The unit is a
   literal, so the emitter knows which shape to spell —
   `sp_clock_ns(id, res, name)` for `:nanosecond`,
   `(sp_clock_ns(…) // 1000_i64)` for `:microsecond`,
   `(sp_clock_ns(…).to_f64 / 1000000000.0)` for the default — and each is a
   concrete Int64/Float64 the existing `.class` rendering already names
   `Integer`/`Float`. Verified in a standalone program (`/tmp/exp/clock/final.cr`):
   the six shapes build under `--release` and answer Int64/Float64/true/0 as
   listed above, and the `Errno::EINVAL` raise reports
   `Invalid argument - clock_gettime(100)`.

## Result

Implemented in `src/codegen_crystal.c`: `cr_clock_id_of`, the `Process::CLOCK_*`
arm of `cr_const_remap`, the `clock_gettime`/`clock_getres` arm of
`cr_emit_call_special` (gated to a `Process`/`::Process`/bare receiver, no
program `Process` type and no program method of the name), and the gated
`sp_clock_ns` prelude. A clock that is not an Integer id or a `:CLOCK_*` name,
and a unit that is not a literal Symbol, stay named refusals.

Manifest delta is exactly the six programs (2,286 → 2,292 emitted): all six go
REFUSED → PASS byte-identical to their pinned `.expected` (and to live CRuby
4.0.9), and a targeted corpus run of them reports 6 PASS. Of the 46 corpus
programs that mention `clock`, 42 were refused and 4 (`test_poly_match_interp_pattern_user_claimed`,
the three `test_rows_value_dropped_*`) are baselined PASS with `clock` only as a
local, ivar or method name — none of them re-emits. Gate green,
agree=129 refuse=16 diverge=0, inventory clean at 32 rows.
