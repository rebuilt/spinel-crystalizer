# n181 — the `chomp:` / `encoding:` keyword family on IO/File reads

Iteration 38, phase n181. Item: the six sole-obstacle programs of the
`a keyword-argument hash in a positional position` bucket that read lines from
an IO/ARGF/File. Measured at the n180 HEAD (9a911cc19) with
`SPINEL_CRYSTAL_WHYS=1`:

| program | keyword sites | status |
|---|---|---|
| test/argf_gets_chomp.rb | 6 | REFUSED |
| test/boxed_file_gets_args.rb | 6 | REFUSED |
| test/file_readlines.rb | 2 | REFUSED |
| test/file_readlines_long_line.rb | 2 | REFUSED |
| test/io_lines_chomp_paragraph.rb | 21 | REFUSED |
| test/io_stdin_lines_chomp_paragraph.rb | 3 | REFUSED |

All six refuse on that reason ALONE, but the seam behind it is not one seam:
`io_lines_chomp_paragraph.rb` alone exercises Ruby's whole `IO#gets` surface
(paragraph mode, a limit in the middle of a character, invalid UTF-8 leads,
`each_line(sep, limit, chomp:)`, `foreach`, `lineno`), so this turn claims the
shapes whose Ruby answer is exactly expressible and refuses the rest BY NAME.

## Probes (Crystal 1.19.1, the toolchain here; CRuby 4.0.9)

`IO#gets` overloads in Crystal 1.19.1 — note the no-argument form chomps by
DEFAULT, the opposite of Ruby:

```
IO#gets(delimiter : Char, limit : Int, chomp = false)
IO#gets(chomp : Bool = true)
IO#gets(limit : Int, chomp : Bool = false)
IO#gets(delimiter : Char, chomp : Bool = false)
IO#gets(delimiter : String, chomp = false)
```

so `f.gets(chomp: false)`, `f.gets(3, chomp: true)`, `f.gets("X", chomp: true)`
and `STDIN.gets(chomp: <Bool>)` are all exact Ruby spellings. There is NO
overload for a String delimiter beside a limit, for a nil delimiter, and an
EMPTY String delimiter reads the rest of the stream instead of Ruby's paragraph
mode:

```
CRuby  File.open("p1.txt") { |f| p f.gets("") }   # "a\nb\n\n" (paragraph)
Crystal                                           # "a\nb\n\nc\n\n\nd" (all)
```

`IO#readline` does not exist in Crystal (`undefined method 'readline'`);
`IO#read_line` is the raising sibling and `f.read_line("X")`, `f.read_line(2)`,
`f.read_line(chomp: true)` all answer Ruby's value; at EOF it raises
`IO::EOFError`, whose `.class` renders `IO::EOFError` where Ruby prints
`EOFError` (the demangler has no arm — a separate seam boxed_file_gets_args
needs).

`File.readlines` with a keyword is not emitted at all today (the translator has
only the `argc == 1` arm, `File.read(path).lines(chomp: false)`). CRuby:

```
File.readlines(p, chomp: true)                 # ["alpha","beta","gamma"]
File.readlines(p, encoding: 'utf-8')           # accepts the keyword, UTF-8 bytes
File.readlines(p, chomp: true, encoding: 'utf-8')
```

Crystal's `String#lines(chomp: true)` answers Ruby's `readlines(chomp: true)`
for `\r\n`, a NUL byte inside a line, and a line far longer than 4095 bytes
(probed: 8191/2/5002-byte rows match the `.expected`); Crystal's String is
byte-based, so the NUL row is exact too.

Ruby's `chomp:` is TRUTHINESS, not Bool (`gets(chomp: 0)` chomps,
`gets(chomp: nil)`/`false` keep, `chomp: ""` chomps) — probed. `argf_gets_chomp`
passes `c = [true, 0][0]`, so the emission is `sp_truthy(<value>)`, which the
prelude's `Bool`/`Nil`/generic overloads already answer.

Paragraph mode (`sep == ""`), probed on CRuby over eight contents and matched
byte-for-byte by the Crystal helper below: skip leading `"\n"` bytes; nil when
that reaches EOF; then read until two CONSECUTIVE `"\n"` bytes (yesterday's
`"\r\n"` is content, so a whole `"\r\n"` file is one paragraph); `chomp: true`
strips every trailing `"\n"`/`"\r\n"` (`"a\nb\n\n".chomp("")` is `"a\nb"`); a
limit caps the paragraph's bytes (`gets("", 3)` on `"a\nb\n\nc\n\n\nd"` is
`["a\nb", "c\n\n", "d"]`).

## Landed

1. `File.readlines(path, chomp: <v>)` → `File.read(path).lines(chomp: <bool>)`;
   `File.readlines(path, encoding: '<utf-8 literal>')` → the same ignoring the
   (side-effect-free, UTF-8-naming) argument; `File.readlines(path, sep)` and
   `(path, sep, chomp:)` → the existing `sp_rb_lines` (the same helper
   `String#lines` uses, so paragraph/`nil`/multi-byte separators agree).
2. `ARGF|STDIN|bare gets(chomp: <v>)` and `IO#gets(chomp: <v>)` → Crystal's
   `gets(chomp: <truthiness>)`; the `.not_nil!` rule of the existing arms is
   kept for a nil-intolerant site.
3. `IO#each_line(chomp: <v>) { }` in STATEMENT position → Crystal's
   `each_line(chomp: <truthiness>)`.
4. `IO#gets("")` / `gets("", chomp:)` / `IO#gets("", <limit>)` /
   `gets("", <limit>, chomp:)` → the new gated `sp_rb_io_gets_para(io, limit,
   chomp)` (paragraph mode as probed above), so `$stdin` and `File#gets("")`
   are honest instead of reading the whole stream.
5. Everything else keeps a NAMED refusal: a nil separator, a String separator
   beside a limit, a `readline` shape, `each_line` with a separator/limit/used
   value, and any other keyword.

## Manifest delta

`bash scripts/crystal_emission_manifest.sh generate`: **exactly 4 programs**
(2,586 emitted / 6,573 refused of 9,159), no collateral:
`test_argf_gets_chomp`, `test_file_readlines`,
`test_file_readlines_long_line`, `test_io_stdin_lines_chomp_paragraph`. All four
re-ran through `scripts/crystal_corpus.sh` (4 programs) → **4 PASS**, byte
identical to CRuby 4.0.9 under the corpus's `/dev/null` stdin (the ARGF test
still evaluates its `chomp:` argument and prints `flag` before its nil).
`test_boxed_file_gets_args` and `test_io_lines_chomp_paragraph` keep their
refusals (21 → 14 and 6 → 6 keyword sites respectively) on the seams named in
the docs phase entry.

Measured facts a later turn should NOT re-derive:

- a mixed-literal IO receiver (`[File.open(p), 0][0]` stored in a local) is
  `File | Int64` in the emitted program, so every reader on it needs the
  parked emitted-union dispatch, not a wider `ioish` predicate;
- Crystal 1.19.1's `IO#gets` overload set is listed above; `gets("")` reads the
  whole stream and `IO#readline` does not exist (`IO#read_line` does);
- `sp_demangle_class_name` has no `IO::EOFError` arm, so `.class` of a
  `read_line` EOFError prints `IO::EOFError` where Ruby prints `EOFError`
  (the helper is gated on `uses_class_of_exc || uses_demangle_class`, so the
  arm is a small delta);
- the rest of the semi-obstacle bucket at this HEAD is 15 single-site programs
  whose shapes are each a different rung (Data/Struct keyword constructors,
  `Time.new(..., in:)`, `named_captures(symbolize_names:)`, `Process.spawn`
  `out:`/`err:`, `**{k: v}` into a yield, a boxed `each_pair` key type).
