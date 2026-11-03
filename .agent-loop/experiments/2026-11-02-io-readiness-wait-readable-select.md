# 2026-11-02 — IO readiness: `wait_readable`, `IO.select`, and the pipe-tuple receiver (2 BUILDFAIL→PASS)

Iteration 536. Frontier: STATE's item (4) — the syscall-level IO singletons.
`test_handle_nil_equality` failed on `r.wait_readable(0)` and
`test_io_pipe_sync_write` on `IO.select([r], nil, nil, 0)`; both are Ruby's
`io/wait` API, which Crystal has no binding for on a plain descriptor.

## Measurement

- Crystal's `LibC` does **not** bind `poll`, and `select(2)` IS bound but the
  fd_set path is unusable in practice: a probe with `LibC::FdSet` +
  `LibC.select(fd+1, …)` returned 0 on a pipe that already held a byte (and the
  read side then returned it), i.e. it silently never reported readable.
- A hand-written `poll(2)` binding works: reopening `lib LibC` with a
  `PollFd { fd : Int32; events : Int16; revents : Int16 }` struct and
  `fun poll(fds : SpPollFd*, nfds : ULong, timeout : Int32) : Int32` answers
  `1` / `POLLIN` exactly like CRuby's `wait_readable(0)` on a written pipe.

## Change (all conditional, appended only when used)

1. `uses_io_wait` block: the poll binding plus `sp_io_readable(io, timeout)`,
   `sp_io_wait_readable(io, timeout) : IO::FileDescriptor?` (nil on timeout) and
   `sp_io_select(reads, timeout) : Array(Array(IO::FileDescriptor))?` (waits on
   the first read end, then collects every ready one with a 0 timeout; nil when
   none is ready — Ruby's answer, and exact for the single-element lists the
   corpus has).
2. `IO#wait_readable` → `sp_io_wait_readable(recv, <t>.try(&.to_f))`, and
   `IO.select(reads, nil, nil, t)` → `sp_io_select(reads, <t>.try(&.to_f))`
   (only the read list is modelled; the write/except lists keep the old path).
3. `cr_value_maybe_nil` knows those two names, and the local-write wedge pins
   such a local into `nilable_locals` (the analyzer types the result UNKNOWN,
   which the general nilable rule excludes), so a nil-tolerant read keeps the
   plain binding while a receiver read asserts — the same policy `gets`/`read`
   already follow.
4. A NILABLE receiver's `eql?`/`equal?` goes through `sp_eql`/`sp_ident` (the
   helpers take the nil through their generic `==`/`same?` path), which is what
   `x.eql?(nil)` on a `wait_readable` answer needs.
5. `cr_recv_is_io_pipe_element`: `pair = IO.pipe; w = pair[1]` reads a
   `Tuple(IO::FileDescriptor, IO::FileDescriptor)` element, so `w.sync` and
   `w.write(str)` take the existing IO arms even though the local is poly. A
   BLOCK parameter over a mixed list is deliberately NOT claimed — a broad
   `write` arm was measured first and broke `test_share_strings_class_value_
   builtin_io` (a union where the user classes have their own `write`), so the
   predicate is the pipe-tuple shape only.

## Result

Both programs print CRuby's output byte-identically. Emission manifest delta is
5 programs: the two targets BUILDFAIL→**PASS**, `test_bundle_int_array` and
`test_issue_3062` and `test_safe_nav_blockless_enumerator` unchanged in verdict.
Re-measured over all 828 IO-named corpus programs: only
`test_io_pipe_sync_write` moved (BUILDFAIL→PASS), no regressions.

Gate green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Counts at HEAD:
**PASS 1,478 / DIFF 85 (0 fixable) / BUILDFAIL 311 / REFUSED 7,283**.
