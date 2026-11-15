# 2026-11-14 — Ruby's `String#lines` separator/`chomp:`/block surface, and the `chars`/`bytes` block forms

Item: the `## NEXT` the driver's iteration-3 handoff named — Ruby's
self-returning String element iterators with a block (`chars`, `bytes`,
`lines`) on a definite String. Sized by the whole-why-set scan: three corpus
programs have their ENTIRE `SPINEL_CRYSTAL_WHYS` set inside the family
(`test/string_enum_block_returns_self`, `test/string_lines_block_separator`,
`test/string_lines_paragraph_mode`), all REFUSED today.

## Probe 1 — what `String#lines` actually is (`/tmp/exp/lines`)

Crystal's `lines` takes only `chomp:` and rejects a block, so the whole
separator/paragraph/block surface needs a hand-written helper. Rather than
reason about Ruby's `io_getline` paragraph mode, the answer was measured:
`matrix.rb` asks CRuby 4.0.9 for 46 subjects × 10 separator forms ×
`chomp:` both ways = **1,012 rows**, hex-encoded so no inspect dialect is
involved, and `check.cr` computes each row from the candidate model:

```
$ ruby matrix.rb > matrix.ref && crystal build -o check check.cr && ./check matrix.ref
mismatches=0
```

The model, in the order the probes forced:

1. **`sep` nil** — no split at all: `[s]`, even for `""` (so `"".lines(nil)` is
   `[""]` while `"".lines("\n")` is `[]`). `chomp:` removes nothing here.
2. **empty subject** — `[]` for every other separator.
3. **a plain separator** — split AFTER each non-overlapping occurrence and keep
   it on the piece; a run of separators therefore yields pieces that are just
   the separator (`"a,,b".lines(",")` → `["a,", ",", "b"]`); a trailing empty
   piece is not produced; a multi-character separator works (`"a--b--c"` →
   `["a--", "b--", "c"]`).
4. **`sep == ""` — paragraph mode.** Lines keep their `\n`; a chunk accumulates
   lines and ends after it consumes a BLANK line (`"\n"` or `"\r\n"`) when it
   already had content — which is why `"\n\na"` is `["\n\n", "a"]` and not
   `["a"]`; blank lines BETWEEN chunks are skipped, which is why five newlines
   give one chunk `["\n\n"]`. A chunk with no blank line after it runs to the
   end of the string and keeps its own terminator (`"a\n\nb\n"` → `["a\n\n", "b\n"]`).
5. **`chomp: true`** has three different meanings, all measured:
   * nil separator → nothing is removed (`nil chomp=true "a\n"` → `["a\n"]`);
   * a plain separator → the piece's trailing separator is removed, EXCEPT that
     when the separator is `"\n"` a trailing `"\r\n"` goes as a unit
     (`"a\r\nb".lines("\n", chomp: true)` → `["a", "b"]`) — Ruby's `chomp(sep)`
     CRLF rule;
   * paragraph mode → the terminating blank line AND the last content line's
     terminator are removed, while a final chunk with no blank line after it
     keeps its newline (`"a\n\r\nb\n"` → `["a", "b\n"]`, `"a\n\n"` → `["a"]`,
     `"\n\n"` → `[""]`).
   The first two attempts each got a family wrong: "remove the literal
   separator" missed the CRLF rule (10 mismatched rows), and "strip the trailing
   newline run" would have stripped `b\n`'s newline where CRuby keeps it.

Two things the emitter must therefore refuse rather than guess: a separator
whose value is not a String (Ruby's `TypeError`) and a `chomp:` argument that is
not a literal boolean. No corpus program writes `$/`, so the default separator
is `"\n"` (the same assumption the existing `each_line` arm already makes).

## Probe 2 — the block forms do not need new helpers

`/tmp/exp/lines/iterprobe.cr` runs the prelude's existing `sp_each_char_iter`
and `sp_each_byte_iter` against exactly the shapes the target programs use
(`r = s.chars { |c| print c }`, `sum = 0; r = s.bytes { |b| sum += b }`, and the
same over a `String | SpStr` union receiver). Output:

```
abc / true / abc / 294 / true / 201 / 2 / true
```

so each helper yields Ruby's element (a one-character String; an `Int64` byte —
`sum` reaches 294, which a `UInt8`/`Int32` element would not: `sum = 0` is an
Int64 slot) and answers the SAME receiver object (`r.equal?(s)` → true), which
is what `test/string_enum_block_returns_self` and the `equal?` lines of
`test/string_lines_block_separator` ask for. The probe also confirms the
emission gap the handoff named: writing the call natively with a block is a
build error —

```
Error: 'String#chars' is not expected to be invoked with a block, but a block was given
```

(`bytes` behaves the same), which is why claiming `chars`/`lines` has to take
the `bytes` block form in the same rung: claiming only the first two would
EXPOSE that text on `test/string_each_char_in_yielding_method`'s shape.

## Conclusion

* `lines`: keep the native `.lines(chomp: false)` for a zero-argument,
  blockless call (so no baselined program re-emits), and route every other
  shape through a gated `sp_rb_lines` / `sp_rb_lines_each` pair carrying the
  model above; a non-String separator, a non-literal `chomp:`, a splat or a
  second argument keeps the named refusal.
* `chars` with a block on a definite String: the `each_char` block arms' logic,
  factored into one function both names call (`sp_each_char_iter`, or the
  mutable-handle `sp_each_char_mut` when the block hands its value to a user
  object — `cr_read_is_escaping_str_iter_param` learns the `lines` name at the
  same time so the callee's parameter and the yielded value stay consistent).
* `bytes` with a block: `sp_each_byte_iter`, same gate as the Int64
  blockless arm.
* Still refused: a bare blockless `each_codepoint` (Ruby's Enumerator value),
  `each_byte` on a definite String, and a binary String's codepoints.

## Result (measured)

`bash scripts/crystal_emission_manifest.sh generate` moves **exactly three**
programs (emitted 2,115 -> 2,118): `test_string_enum_block_returns_self`,
`test_string_lines_block_separator`, `test_string_lines_paragraph_mode`. All
three are `REFUSED` in the committed baseline; run through the corpus harness
(`scripts/crystal_corpus.sh` over just those three) all three are **PASS**, and
each built `.cr` was separately diffed byte-for-byte against live CRuby 4.0.9.
Because the manifest is byte-identical for the other 9,156 programs, nothing
else can move: **+3 PASS, 0 regressions, 0 new DIFF**, so the inventory is
untouched.

## Two gotchas found on the way (both cost an hour)

* **Emit and build from the same path.** An emit loop that wrote
  `/tmp/exp/<name>.cr` and a build loop that read `/tmp/exp/lines/<name>.cr`
  produced three phantom `BUILDFAIL`s (one of them the `undefined constant
  TypeError` that had already been fixed) and nearly caused a correct source
  tree to be reverted. Confirm the failing text is in the file the compiler is
  actually reading before touching the source.
* **`/tmp` is shared and not durable.** A concurrently running agent loop
  (another repository on this machine) removed this turn's scratch:
  `/tmp/exp/lines/{matrix.rb,check.cr,matrix.ref}` and a completed subset
  `results.txt`. The measured model survives in this note; re-measure it from
  `## The `lines` model` before trusting a number quoted from a deleted file,
  and copy any `results.txt` out of the run directory the moment it appears.
