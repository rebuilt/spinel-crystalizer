# 2026-10-29 — the IO surface on `STDOUT`/`STDERR`/`STDIN` (+2 PASS)

## Why

Iteration 214 mapped `$stdout`/`$stderr`/`$stdin` to Crystal's three IO
constants and left six BUILDFAILs, all "the method, not the receiver":

| emission | CRuby | Crystal |
|---|---|---|
| `STDOUT.write(99)` | writes `"99"` (any object goes through `to_s`), answers the byte count | `write` takes a Slice |
| `STDOUT.write("a", "b")` | writes each, answers the total | one argument only |
| `io.fileno` | the descriptor number | `fd` |
| `io.sync` | the mode | `sync?` |
| `io.sync = 1` | truthiness sets the mode, the call answers `1` | must be a Bool |
| `io.eof?` | non-consuming EOF test | no `eof?` at all |

## Landed

- `write`: the arm now also accepts a `$stdout`-style receiver and coerces a
  non-String/StrBuf argument with `.to_s` (Ruby's IO#write is `to_s`); a
  multi-argument form goes through a gated `sp_io_write_many` wrapper that
  writes each and sums the byte counts.
- `fileno` → `fd.to_i64`; `sync` → `sync?`; `sync=` takes the truthiness
  (Bool compares `== true`, nil is false, a statically non-nil kind is true).
- `eof?` is refused by name: Crystal's `IO::FileDescriptor` has no
  non-consuming EOF test, and a peek-based one would block on a pipe or
  terminal — a named refusal is honest, a wrong answer is not.
- a `cr_recv_is_io_const` predicate so the arms also fire for the three globals
  (whose analyzer type is poly) and for the Ruby constants.

## Measured

All 74 corpus programs mentioning the three globals (against the adopted
baseline, which predates 214):

| old → new | programs |
|---|---|
| BUILDFAIL → PASS | 5 (`test_if_else_void_branch_value`, `test_kernel_puts_nul`, `test_std_streams_not_reassigned` from 214; `test_io_handle_value_surface` and `test_io_write_stdout_stderr` from this rung) |
| BUILDFAIL → REFUSED | 3 (`test_stderr_reassigned_to_stdout`, `test_std_stream_singleton_gc`, `test_stdin_io` — the `eof?` refusal) |
| anything → worse | 0 |

Three IO programs remain BUILDFAIL, all at the **poly boundary**: a local
holding `[counter, STDOUT][i]` or `[io, 1][i]` needs per-arm dispatch, not a
name fix (`test_io_sync_assign_value`, `test_poly_io_handle_methods`,
`test_poly_write_nilable_int_io_converted`). Manifest delta: 5 CHANGED + 1
NOW-REFUSED, all IO programs.

Expected adopted-relative: **PASS 1,082**, DIFF 70, BUILDFAIL 353, REFUSED
6,432.

## Measured and dropped: `Exception#message` is never nil

The survey's 3-program `undefined method 'sub' for Nil` cluster is
`e.message.sub(...)`: the runtime's `Exception#message` override answers
`@message || class name` but Crystal *declares* it `String?`. Emitting
`.message.not_nil!` for a TY_EXCEPTION receiver was tried: it built all three
programs, but each then diverged on **error-message text** (Crystal's Dir
error wording; the comparison-error rewrapping) — 3 BUILDFAIL→DIFF and zero
PASS. Reverted: a new DIFF is not worth it, and the message text is a separate
family.
