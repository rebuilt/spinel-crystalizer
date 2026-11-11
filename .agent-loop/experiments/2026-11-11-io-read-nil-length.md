# IO#read(nil) reads the rest of the stream

Item: `test_file_read_nil_length` (BUILDFAIL in the baseline).

## Hypothesis

Ruby's `IO#read(nil)` reads the rest of the stream (and answers `""` at EOF),
while the emitted call routes every length through
`sp_io_read(io : IO, n : Int)` (`src/crystal_runtime.h:1165`), so a literal-nil
length and a maybe-nil local (`len` of `[nil, 3].each`, analyzer type
`TY_POLY`) do not build.

## Probe (CRuby, `/tmp/exp/io_nil_read/probe.rb`)

```ruby
f.read(2)     # "ab"
f.read(nil)   # "cdef"
f.read(nil)   # ""      <- EOF answers "", not nil
r.read(nil)   # "xyz"   <- a pipe reads to end
r.read(nil)   # ""
```

## Emitted shape and the analyzer types of the length

`bin/spinel --target crystal test/file_read_nil_length.rb -S` emitted
`p(sp_io_read(f, nil))`, `p(sp_io_read(g__bp45, n))` (`n = nil`) and
`p(sp_io_read(g, len))`. A temporary `fprintf` in the read arm printed the
argument's `nt_kind`, `comp_ntype` and `cr_node_maybe_nil`:

| call | kind | ty | maybe_nil |
|---|---|---|---|
| `f.read(2)` | 82 (Integer) | 3 (TY_INT) | 0 |
| `f.read(nil)` | 109 (Nil) | 2 (TY_NIL) | 1 |
| `g.read(n)` (`n = nil`) | 97 (LocalRead) | 50 (TY_POLY) | 0 |
| `g.read(len)` | 97 (LocalRead) | 50 (TY_POLY) | 1 |

So the literal nil and `len` (a nilable-Int slot) are recognised already, and
`n = nil` is recognised by following the local's single write to its
`NK_NilNode` value.

## Fix

`cr_arg_may_emit_nil` (literal nil, `nullable_int`, `obj_may_nil`, or a single
write of a nil literal) gates a gated runtime arm `sp_io_read_may(io, n : Int?)`
(`gets_to_end` for nil, `sp_io_read` otherwise), emitted only when a program
needs it (the prelude placement is after the body, since the flag is set during
body emission — a header placement silently emitted nothing).

## Result

`test_file_read_nil_length` BUILDFAIL→**PASS**, byte-identical to CRuby
(`/tmp/exp/io_nil_read/fr4.cr` built and diffed against `ruby`). Manifest delta
is exactly that one program (2,009 emitted / 7,150 refused, unchanged totals).
