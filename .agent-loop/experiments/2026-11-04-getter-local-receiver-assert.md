# A local bound from a nilable getter asserts at a receiver read

Iteration 626 (2026-11-04), M3 item: the BUILDFAIL row
`str_str_hash_nullable_bracket_assign` (the second member of the
"`[]?` on a `Hash | Nil`" cluster).

## Hypothesis

`m = hh.h` binds a local to a getter over a nilable ivar, so the emitted
Crystal type is `Hash(String, String) | Nil`. The next `m["a"]` is a
nil-tolerant use (an argument of `puts`), so the index arm emits `m["a"]?` —
but `Nil` has no `[]?`, and the build failed. In Ruby a nil RECEIVER is a
NoMethodError; only the KEY MISS is the nil answer. The local was not
registered as nilable, so no `.not_nil!` was emitted at the receiver position.

## Commands and probes

```
bin/spinel --target crystal test/str_str_hash_nullable_bracket_assign.rb -S > p.cr
crystal build --release -o p.bin p.cr
```

Before: `Error: undefined method '[]?' for Nil (compile-time type is
(Hash(String, String) | Nil))` at `puts(m["a"]?)`.

## Change

In the first-binding rule that already marks pop/shift/read/wait_readable
locals as `nilable_locals`, a local whose value is a call recognised by
`cr_recv_nilable_getter`/`cr_recv_nilable_reader` (a getter over a nilable
ivar) is marked too, but only when some read is not nil-safe (the same guard
the neighbouring rules use). `cr_emit_recv` then appends `.not_nil!` at a
receiver position: `(m).not_nil!["a"]?`.

## Result

The target is byte-identical to CRuby. Manifest delta is exactly that program
(HASH-only); the one-program corpus run is PASS (was BUILDFAIL), **0
regressions**. Gate green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2).
Expected at HEAD **PASS 1,543 / DIFF 37 / BUILDFAIL 301**.

## Measured and reverted

`test_yield_receiver_builtin_reopened` needs `class Float` emitted as
`struct Float64` (Crystal's Float is a struct). That fix made the program
build one step further, then Crystal's own `Int#>>` broke because the
program's `class Integer; def abs = "int-abs"; end` reopen overrides
`Int#abs`, which the stdlib calls internally (`self >> count.abs`). Ruby's C
internals never dispatch through the Ruby method, so this needs a
reopened-builtin dispatch model (emit the user method under a helper name and
route the program's calls to it), not a one-line kind mapping. Reverted; the
change affected only that program.
