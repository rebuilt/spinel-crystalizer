# IO#each_line / IO#readlines with separator, limit and `chomp:` (phase n243)

## Hypothesis

`test/io_lines_chomp_paragraph` has 12 obstacles at HEAD: ten `a
keyword-argument hash in a positional position` on `each_line`/`File.foreach`
(which the analyzer rewrites to `each_line`) / `IO#readlines`, one `a used
IO#each_line`, and one `gets with an argument shape` left by a POLY
separator. The chomp-only `IO#each_line` arm at HEAD handles exactly one
keyword hash; every separator/limit shape reaches the generic emitter and its
keyword hash is emitted positionally.

Ruby's `each_line` and `readlines` are repeated `gets(sep, limit, chomp:)`
reads, and the backend already has a probed Ruby-faithful reader
(`sp_rb_io_gets`) from phase n242. So a loop over it should claim the 11
argument shapes, leaving only the poly `gets`.

## Measurement (cheap probes, before touching the emitter)

* `test/io_lines_chomp_paragraph.rb` with `SPINEL_CRYSTAL_WHYS=1` fails on a
  `KeywordHashNode` whose parent chain is `CallNode each_line`/`readlines`.
  A temporary build that printed the failing node id showed the shapes:
  8 `each_line` keywords, 2 `readlines`, 1 used `each_line`, 1 `gets`
  (a CallNode separator with a synthesized `chomp: false`).
* Hand-written probes for each shape (`/tmp/exp/ilcp`):
  * `f.each_line("")` emits Crystal's `each_line("")` and then **HANGS** at
    run time (Crystal's `gets(delimiter : String)` with an empty String never
    advances). This is a latent divergence in the emitted set.
  * `f.each_line(nil)` does not build (`gets` has no Nil overload).
  * `f.readlines("")` does not build (Crystal's `File#read_lines` takes no
    separator).
  * `File.foreach`/`IO.foreach` are already rewritten by the analyzer into
    `File.open { |f| f.each_line(...) }`, so the each_line arm covers them.
* Paragraph-mode `chomp:` probe against CRuby 4.0.9 (the prelude's old
  `sp_rb_para_chomp` stripped EVERY trailing newline):
  * `"a\nb\n\nc\n"` → `gets("", chomp: true)` answers `["a\nb", "c\n"]` (the
    last paragraph keeps its single trailing newline), and
    `readlines("", chomp: true)` / `each_line("", chomp: true).to_a` agree.
  * `"a\r\n\r\nb\r\n"` is ONE paragraph (two `\n` are not consecutive), so
    `chomp:` leaves it alone.
  * `"a\n\r\n\nb"` answers `["a\n\r", "b"]` — exactly the final two `\n`
    bytes of the matched terminator are removed.
* Limit rules (CRuby): `each_line(0)`/`readlines(0)` raise
  `ArgumentError: invalid limit: 0 for each_line|readlines` before reading;
  a negative limit means no limit; `gets(0)` (not each_line) answers `""`.

## Result

* New `sp_rb_io_each_line` / `sp_rb_io_readlines`: a loop over
  `sp_rb_io_gets` with the limit normalised (0 raises, negative → nil).
* `sp_rb_para_chomp` now removes only the matched final `"\n\n"` pair.
* The each_line arm claims every separator/limit shape (nil, `""` paragraph,
  String, lone-Integer limit, computed chomp through `sp_truthy`), with a
  `tap` wrap for a used value and a named refusal for a used break. The chomp
  keyword-only arm keeps Crystal's native spelling and now `tap`s a used
  value instead of refusing.
* `IO#readlines` with any argument goes through `sp_rb_io_readlines`.

The target drops from 12 obstacles to exactly the poly `gets` (line 81), so
it stays REFUSED this phase. Manifest delta is three programs (the paragraph
helper text in `test_boxed_file_gets_args`,
`test_io_stdin_lines_chomp_paragraph`, `test_loop_yield_root`); a 19-program
`.gets`/`readline`/`readlines`/`foreach` subset reports the same 11 PASS and 8
REFUSED rows, no PASS regression, no new DIFF. **0 PASS gained, 0 lost.**

The remaining seam is the POLY separator of `f.gets(opts[:sep])`: the
analyzer synthesizes `chomp: false`, the separator's static type is `TY_POLY`
(a `(Int64 | String | Nil)` union at emission), and a run-time dispatch would
have to reproduce Ruby's arg processing (nil → read the rest, String →
separator, Int/Float → limit, else `TypeError: no implicit conversion of X
into Integer`).
