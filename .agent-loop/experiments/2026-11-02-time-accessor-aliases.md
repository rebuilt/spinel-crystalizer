# 2026-11-02 — Time's `tv_*` / `gmt?` accessor aliases (+1 PASS, 1 exposure)

Iteration 490. The frontier's top item (`String#gsub` with a `Regex | String`
pattern) is a multi-rung program (measured at iteration 489: Ruby's blockless
`gsub` answers an Enumerator the backend does not model). Two cheap name rungs
were measured this turn before one landed.

## Measured and REJECTED: `Array#append` → `push`

Ruby's `Array#append` IS `#push`, and the emitter refused it by name
("Crystal spells Array#append `push`"). Implemented as a container rename plus
the missing-table entry removed, then measured over the **51** corpus programs
that mention `.append`: **1 PASS** (`test_array_push_multi_arg`) and **9
REFUSED→BUILDFAIL exposures**, 41 still refused. The nine exposures are the
mixed-container widening tails (`sp_store_any` with an `Array(Int64)` and a
String, `push` on a concrete `Array(Int64)` receiving a non-Int, a zero-argument
`append` where Crystal's `push` requires one, `undefined method 'm' for
SpValue`) — no single seam, so the trade is 1 PASS for 9 build errors. The
iteration-480 precedent (2 PASS / 11 exposures, reverted) applies: reverted.

## Landed: Time accessor aliases

`test/time_subsec_utc` was REFUSED at `g.gmt?`. Ruby's Time has three exact
aliases the backend lacked:

| Ruby | Crystal | note |
|------|---------|------|
| `Time#gmt?` | `Time#utc?` | same presentation flag |
| `Time#tv_sec` | `Time#to_unix` | Ruby's `tv_sec` IS `to_i` |
| `Time#tv_usec` | the `usec` spelling already emitted | alias of `usec` |
| `Time#tv_nsec` | the `nsec` spelling already emitted | alias of `nsec` |

`tv_sec`/`gmt?` are renames keyed on a `TY_TIME` receiver (a user method of the
same name always wins); `tv_usec`/`tv_nsec` join the existing zero-argument
`usec`/`nsec` arms. A POLY/unknown receiver keeps the refusal: the emitted
Crystal type is then a union, and the one corpus program that would benefit
(`test_time_in_container_accessors`) is blocked immediately after by
`Time#to_r`, which needs the parked Rational representation — so widening the
rename there would only add a build error for no gain.

## Result

`test/time_subsec_utc` REFUSED→**PASS** (byte-identical on all 9 lines).
`test_time_in_container_accessors` was refused ONLY on `tv_sec`; with the rename
it emits and stops on `Time#to_r` (`undefined method 'to_r' for Time`), i.e.
REFUSED→BUILDFAIL — recorded as a debt to the Rational rung, not chased.
Manifest delta is exactly those two programs.

Gate green (`JOBS=12`: build, refusal gate, emission manifest regenerated with
exactly those two rows, DIFF inventory unchanged, ledger agree=107 refuse=19
diverge=2).

Expected at HEAD: **PASS 1,436**, DIFF **90**, BUILDFAIL **320**, REFUSED
**7,311**.
