# IO#gets / #readline separator, limit and `chomp:` (2026-12-03)

## Hypothesis

`test/boxed_file_gets_args` was refused only at `a keyword-argument hash in a
positional position` (6 sites). The handle is `def fresh(path) =
[File.open(path), 0][0]`, so the analyzer's kind for `f` is poly even though the
emitted value is a `File`; the existing gets arm required `comp_ntype == TY_IO`
and never fired. Behind the keyword refusal the emitted shapes were also wrong:
Crystal's `IO#gets` has no String-separator+limit overload and no `IO#readline`
at all, and a nil separator has no overload.

## Measurement (CRuby 4.0.9 vs Crystal 1.19.1)

`ruby probe*.rb` and a hand-written Crystal `hand.cr` (recorded under
`/tmp/exp/gets/`) over a File, a pipe and a mixed-literal handle:

- `gets(4)` is the LIMIT (`/n`), not a separator; a lone Integer argument means
  limit and the separator stays `$/`.
- limit is in BYTES but never splits a UTF-8 character: `gets(2)` on
  `"日本語"` answers `"日"` (3 bytes). Ruby also includes a separator matched
  exactly at the limit (`gets(",", 2)` on `"1,2,3"` is `"1,"`).
- `gets(sep, limit)` stops at the separator or at the limit, whichever first;
  `gets("lo", 4)` on `"hello"` is `"hell"` (the separator is not complete).
- limit 0 answers `""` even at EOF (Crystal answers `nil`).
- `gets(nil)` reads the rest; `gets(nil, 4)` caps it at 4 bytes; `chomp: true`
  with a nil separator strips nothing.
- `chomp: true` strips the MATCHED separator exactly; with separator `"\n"` it
  also strips a preceding `"\r"` (`gets(chomp: true)` on `"a\r\n"` is `"a"`),
  and a last line without `"\n"` keeps its `"\r"`.
- `readline` is `gets` plus `EOFError: end of file reached`; Crystal has no
  `IO#readline`.
- A hand-written Crystal version of the whole test with the helper below was
  byte-identical to CRuby on stdout for all 19 lines; the only remaining
  difference was `$!.class`, which printed `"IO::EOFError"` for Ruby's
  `"EOFError"`.

## Result / conclusion

The helper design (implemented in the prelude, gated on `uses_io_gets_args`)
reads byte by byte, pulls a UTF-8 lead byte's continuation bytes in, stops at
`limit` BETWEEN characters (after the char that crossed it), stops when the
buffer ends with the separator, and applies the probed chomp rule. The emitter
claims only the shapes Crystal cannot spell: a nil separator, a String
separator beside a limit, and a limit beside `chomp:`; the native spellings
(String separator alone, limit alone, `chomp:` alone) are unchanged. A new
`cr_recv_reads_io` recognises an IO the analyzer left poly (stdio constants,
all-IO/mixed literal elements, `IO.pipe` ends, every write of a local answering
one, a method tail that is the cast `[File.open(p), 0][0]` read), and the
zero-argument `IO#read` arm takes it too. `IO#readline` goes through
`sp_rb_io_readline`; `sp_class_of_exc` maps `IO::EOFError` to `EOFError` only
for a program that emits the reader.

`test/boxed_file_gets_args` REFUSED→PASS byte-identically. Manifest delta is
exactly that program. `("q" * 3000).clear` also needed the fresh-String rule:
Ruby's `String#*` allocates a new mutable String, so `cr_str_value_is_fresh`
learned `*` and the literal-clear arm accepts a fresh value.
