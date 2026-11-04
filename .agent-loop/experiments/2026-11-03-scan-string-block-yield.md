# 2026-11-03 (10) — `String#scan` with a String pattern and a block yields its matches (1 DIFF→PASS)

## Why this instead of the queued item

The queue's top actionable item was `\K`'s `=~` position model (to unblock
`test_regexp_unsupported_escapes`). Last turn measured it as a match-semantics
rung: the pattern text is identical and Crystal's `=~` reports the post-`\K`
start, so it needs a stripped-pattern search plus the seven escape translations,
and `test_regexp_keep.rb` (the only other `\K` user) is REFUSED anyway. This turn
took the `String#scan` block defect instead: same +1, two lines of runtime plus a
static-shape extension, and a measurable regression surface (151 programs use
`scan`).

## The defect

`"cababa".scan("ba") { |m| ... }` printed `[]`. The value form worked, so the
pattern dispatch was right; the emitted block helper was not:

```crystal
def sp_scan_ruby_scanstr(s : String, pat : String, &)
  ents = [] of SpScanEnt
  s.scan(Regex.new(pat)) { |m| ... ents << ... }
  ents                      # never yields
end
```

The Regex sibling yields correctly. The String one collected and returned, so
`sp_scan_ruby(s, pat) { |e| yield e }` iterated over nothing, and the user block
was never even type-checked (which is why the program still built).

## Change

1. The block helper yields each entry, mirroring the Regex block helper.
2. A String pattern is converted to a regex verbatim, so `cr_scan_nocap_pattern`
   now answers the capture count for a String LITERAL (and for a local whose only
   write is one, `pat = "an"; s.scan(pat) { }`). With no captures the entry is the
   whole match, and the emitted program takes the existing `sp_scan_ruby_nocap`
   path, whose block parameter is the mutable `SpStr` both Ruby and the
   accumulator pinning expect.
3. `sp_scan_ruby_nocap` gains String-pattern overloads (String and SpStr
   receivers) that delegate to the Regex form.

## Result

`test_string_scan_literal` is byte-identical to CRuby (both failing lines were
the two block forms). The 44 non-REFUSED `scan` programs were re-run through the
corpus harness: **0 PASS regressions**, three DIFF→PASS (`string_scan_literal`
plus the two owed regexp rows from iterations 573/574).

The scan helpers are emitted in the UNCONDITIONAL prelude (the file says "a
program that uses none of the remapped names still compiles them"), so this edit
changes the emitted text of all 1,883 emitted programs; the manifest was
regenerated and the change is exactly the three helper functions. The next
loop-owned FULL run must confirm the baseline, since a subset cannot witness a
prelude-wide re-emission.

Counts at HEAD: PASS **1,511** expected, DIFF 59, 11 rows owed.
