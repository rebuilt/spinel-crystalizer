# IO#print/puts/close on a union receiver (a hash literal holding an IO)

Iteration 655 (2026-11-04), M3 item: the BUILDFAIL row `test_io_puts_print_binary`.

## Hypothesis

`h = { 3 => File.open(path, "w"), 4 => "s" }` emits `Hash(Int64, File | String)`,
so the read `h[3]` has the union type and has neither `print`, `puts` nor
`close` as a single Crystal method (the error was `undefined method 'print' for
String (compile-time type is (File | String))`). Ruby answers all three on every
object: `print`/`puts` through Kernel (the stream write for an IO, stdout
otherwise) and `close` only for an IO (NoMethodError for anything else).

## Commands and probes

```
bin/spinel --target crystal test/io_puts_print_binary.rb -S > io.cr
crystal build --release -o io.bin io.cr      # undefined method 'print' for String
```

A first version of the predicate required the local to be written ONCE, and it
did not fire: the test re-binds `h` to a fresh literal before each I/O block.
Relaxing it to "any write in this scope is a hash literal that mixes a known IO
with another kind" made it fire — the helper dispatches on the run-time value,
so the number of bindings does not matter.

## Change

- `cr_recv_is_io_hash_elem()`: an `x[i]` read of a hash literal (or of a local
  bound to one) whose values mix a known IO stream (`File.open`, `$stdout`,
  `IO.pipe` elements, `TY_IO`) with a non-IO kind. The emitted type is then a
  union, which is the case this helper exists for.
- The `print`/`puts` arms route such a call through `sp_io_print_any` /
  `sp_io_puts_any` (an `IO` overload does the stream write — binary-safe, so the
  embedded NUL survives — and a fallback repeats Kernel's own `print`/`puts`);
  `close` routes through `sp_io_close_any` (IO closes, anything else raises
  Ruby's `NoMethodError: undefined method 'close' for an instance of X`).

## Result

The target is byte-identical to CRuby (8 lines, including the NUL-containing
writes and the byte counts). The emission manifest delta is exactly that one
program, so nothing else in the corpus can move; the one-program corpus run
reports PASS, **0 regressions**, no new DIFF. Gate green (`JOBS=12`; ledger
agree=107 refuse=19 diverge=2). Expected at HEAD **PASS 1,562 / DIFF 37 /
BUILDFAIL 284 / REFUSED 7,274**.
