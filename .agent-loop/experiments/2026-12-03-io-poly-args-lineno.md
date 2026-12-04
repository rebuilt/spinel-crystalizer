# IO reader poly separator/limit, IO#lineno, and File.readlines("") 

Date: 2026-12-03
Item: iteration 61 -- the poly separator/limit of `IO#gets`
(`test/io_lines_chomp_paragraph`, state after n244).

## Hypothesis to test

The driver measured the program refusing at line 81
(`f.gets(opts[:sep], chomp: true)`) with "gets with an argument shape Crystal's
IO has no overload for", and claimed it was the LAST obstacle: one runtime
classifier for the poly positional should make it PASS.

## Experiment

At HEAD (`ef4893b3e`) the mixed literal `opts = {sep: nil, empty: "", lim: 100,
name: "x"}` emits a native `Hash(Symbol, Nil | String | Int64)`, so
`opts[:sep]` is a union, not `SpValue`:

```sh
SPINEL_CRYSTAL_WHYS=1 bin/spinel --target crystal test/io_lines_chomp_paragraph.rb -S
```

A first version of the classifier (sp_rb_io_args1/2 + sp_rb_io_limit, CRuby
probed: a lone String/nil is the separator, any other lone value is the limit
via to_int; with two positionals the first must be String/nil checked first)
emitted the program, and `crystal build` then failed at `f.lineno` (Crystal's
IO has no line counter). Hand-patching the emitted `.cr` with the expected
lineno values (1 and 7) built, and the run showed only two classes of
divergence:

1. `File.readlines(path, "")` used the String#lines("") model, which KEEPS
   leading blank lines and treats a `\r\n` line as a paragraph terminator;
   Ruby's class method uses IO paragraph mode (skip leading `\n`, split only on
   a `\n\n` byte pair). Probed with a fresh CRuby 4.0.9 on 15 strings.
2. `f.gets(limit)` was Crystal's native `gets(limit)`, which splits a UTF-8
   character at the byte limit (Ruby completes the character), and the
   faithful `sp_rb_io_gets` greedily pulled two continuation bytes for `0xC0`,
   `0xE0 0x80`, `0xED 0xA0`, `0xF4 0x90`, `0xF0 0x80` and `\x80` separators.
   Probed per case; Ruby's rule: an invalid lead (or a second byte its lead
   does not allow) ends the read AT the limit, while a valid incomplete prefix
   is completed past the limit; a separator is only matched at a character
   boundary, and only when its first byte can start a character.

So the item was NOT the last obstacle: three rungs were needed.

## Landed

- `sp_rb_io_args1/2` + `sp_rb_io_limit` (gated `uses_io_pos_args`), used by
  gets/readline/readlines/each_line when a positional's kind is unprovable.
- `IO#lineno`/`#lineno=` on a reopened `IO` (`sp_lineno` property), with
  `sp_io_lineno`/`sp_io_lineno_set` (closed stream -> Ruby's IOError), the two
  reader helpers incrementing on a successful read (a limit-0 answer does not,
  as CRuby's does not), and `rewind`/`pos=` resetting it. Gated on a
  pre-emission scan for a `lineno`/`lineno=` call, so no other program moves.
- `File.readlines(path, "")` reads through `sp_rb_io_readlines_path` (opens,
  reads with the IO paragraph model, closes).
- `sp_rb_io_gets`: UTF-8 lead/length validator (`sp_rb_utf8_need` /
  `sp_rb_utf8_cont_ok`, atomic character reads via `IO#peek`), the
  character-boundary separator rule, and a `hit` flag so `chomp:` strips only
  a separator that actually matched (an EOF-terminated record is not chomped).
- `gets(<lone Integer>)` on an actual receiver goes through the faithful
  reader too (a receiverless `gets(5)` stays on the program's own method: a
  baselined PASS defines its own top-level `gets`, caught by the 4-program
  subset run before landing).

## Result

`test/io_lines_chomp_paragraph` matches live CRuby 4.0.9 byte-for-byte
(REFUSED -> PASS). Manifest delta is exactly 3 rows: the target (new emit) and
`test_boxed_file_gets_args` / `test_loop_yield_root` (their `sp_rb_io_gets`
text changed). A 4-program targeted run is 4 PASS, 0 regressions. `toplevel_method_runtime_name`
was initially PASS->DIFF by the receiverless `gets(5)` claim and is restored by
the `recv >= 0` gate.

## Residuals recorded

- `sp_rb_io_gets` does not check a CLOSED or write-only stream before the
  limit-0 shortcut; `f.gets(0)` on a closed stream answers "" instead of
  raising IOError. No corpus program reaches it (the one that tests it is
  refused at `__send__`/boxed-IO seams), so it is a noted gap, not a landing
  regression.
- `test_io_gets_zero_limit` is still blocked by its boxed/`__send__` splat
  reader shape and by `f.pos`/encoding reads, not by the reader itself.
- The next measured program is `test/io_instance_read_surface`, unsupported
  only at `f.sysseek` (1 obstacle).
