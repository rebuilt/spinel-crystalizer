# 2026-10-29 — `$stdout`/`$stderr`/`$stdin` are IO, not SpValue globals (+3 PASS)

## The regression this repairs

The largest first-error cluster of run `20261028-223623` (5 programs) was

```
undefined method 'puts' for SpValue
  SpGlob.stdout.not_nil!.puts(line)
```

Iteration 204's user-globals rung types *every* identifier-shaped `$name` as a
field of the emitted `SpGlob` module, so the three IO globals became `SpValue`
properties and every method on them was a build error. Ruby's `$stdout` is
`STDOUT`, `$stderr` is `STDERR` and `$stdin` is `STDIN` unless reassigned, and
Crystal has the same three constants with the surface these programs use
(`puts`, `print`, `write`, `<<`, `flush`, `gets`, `putc`, `sync`), so the fix is
a direct mapping:

- `cr_scan_globals` skips the three names: no `SpGlob` property is declared for
  them (so the emitted module does not grow a dead slot);
- the read path emits `STDOUT`/`STDERR`/`STDIN`;
- the write path names the refusal: `$stdout = io` redirects Ruby's IO global,
  and Crystal's constants cannot be reassigned. That is Ruby's own distinction
  (the programs that reassign are exactly the ones testing redirection), so a
  refusal is the honest answer, not a silent no-op.

Probe: `$stdout.puts("hi"); $stderr.puts("err"); $stdout.write("x");
$stdout.flush` emits `STDOUT.puts(...)` etc. and runs byte-identically to CRuby.

## Measured

All 74 corpus programs mentioning `$stdout`/`$stderr`/`$stdin`:

| old → new | programs |
|---|---|
| BUILDFAIL → PASS | 3 (`test_if_else_void_branch_value`, `test_kernel_puts_nul`, `test_std_streams_not_reassigned`) |
| BUILDFAIL → REFUSED | 2 (`test_stderr_reassigned_to_stdout`, `test_std_stream_singleton_gc` — they assign the global) |
| anything → worse | 0 |

No PASS lost, no new DIFF. Manifest: 2 NOW-REFUSED + 9 CHANGED, all programs
mentioning the three globals (the other five CHANGED stay BUILDFAIL on
`reopen`/`fileno`/`sync=`-family gaps, which is the next block).

Expected adopted-relative: **PASS 1,080**, DIFF 70, BUILDFAIL 356, REFUSED
6,431.
