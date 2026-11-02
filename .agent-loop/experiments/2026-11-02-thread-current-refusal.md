# 2026-11-02 — Thread.current storage named; three dead ends measured

Iteration 495. The frontier's top items were probed and three were measured and
REVERTED; the one honest step that landed is a named refusal for Ruby's
per-thread storage.

## Landed: `Thread.current[...]` refused by name (2 BUILDFAIL→REFUSED)

`test_poly_class_writer_value` and `test_thread_current_storage_only` both died
on `undefined method '[]' for Thread`: Ruby's `Thread.current[:k]` /
`Thread.current[:k] = v` is a MAP on the current thread, Crystal's Thread has no
such map, and the backend models no per-thread slots. The call-special path now
names the shape (next to the existing `Fiber[...]` refusal), so both programs
become honest refusals. Manifest delta is exactly those two rows.

## Dead end 1: `Integer#pred` in the allowlist

Crystal's `Int#pred` is `self - 1`, so `pred` joined the verified `succ` in the
crystal subset allowlist. Measured over the programs that mention `.pred` (6):
**0 PASS, 1 new DIFF** (`test_promote_int_min_overflow`: the `-2**63` minimum's
predecessor promotes to a Bignum in CRuby, and this backend has no 64-bit
promotion) and 1 REFUSED→BUILDFAIL. Reverted — a new DIFF is not landable, and
the promote family is a documented parked rung.

## Dead end 2: the `undefined constant NoMethodError` seam

`test_time_to_f_nanosecond_count` was blocked only by an emitted
`sp_to_f_any` arm raising `NoMethodError` while `class NoMethodError` is emitted
only under other flags; adding `uses_to_f_any` to that condition builds the
program but it then DIFFs on `1790544731.5609999` vs Crystal's `1790544731.561`
(CRuby's `Float#to_s` is not the shortest round-trip that Crystal prints) and on
the missing `sp_to_f_any(x : Time)` arm (`p b.to_f` on a poly Time raises). Two
more pieces are needed — a Ruby-exact `Float#to_s` (a dtoa port whose blast
radius is every program that prints a Float) and the Time arm — so the flag fix
alone is reverted.

## Dead end 3: user classes named `Channel` / `Slice`

Crystal cannot reopen its own `Channel(T)`/`Slice(T)` generics, so the emitter
refuses a user class with such a name (`4 + 4` programs, sole obstacle). Ruby has
no class of either name, so the `Box -> Sp_Box` spelling was generalized to a
leaf-based `Sp_` rename (`cr_sp_renamed_leaf`) used by the declaration, the
constant path and the type positions. Measured over the 11 programs declaring
`class Channel`/`class Slice`: **0 PASS, 4 REFUSED→BUILDFAIL** — the constructor
call site still spells the bare name (`c = Channel.new()` → Crystal's generic),
and that site does not go through `cr_emit_const_path`. Reverted; the rename
needs the constructor (and probably `is_a?`/`case`) sites converted first.

## Result

No PASS change; the refusal is the step. Gate green (`JOBS=12`, manifest
regenerated with exactly those two rows, DIFF inventory unchanged, ledger
agree=107 refuse=19 diverge=2).

Expected at HEAD: **PASS 1,442**, DIFF **90**, BUILDFAIL **315**, REFUSED
**7,310**.
