# A maybe-nil user-method binding asserts at a receiver read

Iteration 648 (2026-11-04), M3 item: the maybe-nil RETURN model (first piece).

## Hypothesis

`cr_local_write_may_nil()` already recognises a local whose single write is a
bare call to a user method whose tail may answer nil (`def maybe(b) = b ? io :
nil`), but it was only consulted for an array `concat` argument. Crystal infers
such a local as `T | Nil` while the analyzer typed the call concretely, so a
receiver read (`s.puts`) has no method on Nil. The same `nilable_locals` pin the
backend uses for pop/read/getter bindings should mark it, so a receiver read
asserts (Ruby's NoMethodError on nil) and a nil-tolerant read keeps the union.

## Commands and probes

```
# small probe
def maybe(b) = b ? $stdout : nil
s = maybe(true); s.puts "x"; t = maybe(false); p t
bin/spinel --target crystal mn.rb -S > mn.cr && crystal build mn.cr && ./mn
```

Before the change the emitted `s.puts` failed on `IO::FileDescriptor | Nil`.

## Change

- `cr_local_write_may_nil()` accepts a WRITE node as well as a READ node (the
  first-binding path has the write in hand; the read path is unchanged).
- The first-binding rule that marks pop/shift/read/wait_readable/getter locals
  as `nilable_locals` also marks a local whose write is such a call, guarded by
  "some read is not nil-safe" (the same guard the neighbours use).

## Result

Manifest delta is 81 programs (the pin changes `.not_nil!` emission for locals
bound from maybe-nil user calls); the targeted 81-program run keeps its 56
PASSes and moves `test_poly_string_aref_regexp` **BUILDFAIL→PASS**, **0
regressions**. The probe passes. `test_poly_io_handle_methods` is NOT closed by
this alone — its earlier `putc`/`write`/`read` seams remain (the broad static
type gates for those were measured and reverted in 646). Gate green
(`JOBS=12`; ledger agree=107 refuse=19 diverge=2). Expected at HEAD **PASS
1,556 / DIFF 37 / BUILDFAIL 289**.
