# 2026-10-25 — string-faces family: `to_i` width, inspect rendering

- Date: 2026-10-25 (iteration 18)
- Corpus keys: `test_string_to_i_signed_minimum`,
  `test_string_inspect_nonprint_unicode`
- Hypothesis: the two string-faces rows share one seam.
- Cheapest discriminating test: emit/build/diff each against live CRuby.

## Result — two different seams

`test_string_to_i_signed_minimum`: every large parse answered `false`; the
small ones (`0`, `-42rest`, `123_456rest`) were right. The emitter's to_i
rewrite used Crystal's **`String#to_i`, which returns Int32**: a value past
2**31 (including Int64::MIN) overflows into the no-digits `{ 0 }` fallback.
Probe:

```crystal
"-9223372036854775808".to_i64?               # -9223372036854775808
"-9223372036854775808".to_i(strict: false, underscore: true) { 0 }   # 0
```

`test_string_inspect_nonprint_unicode` needs a CRuby-compatible `String#inspect`
renderer: Crystal escapes U+200B/U+FEFF/U+00AD/U+3000 where Ruby prints them
raw, and prints U+0378 (unassigned) and U+E0080 (private use) raw where Ruby
escapes them. That is a rendering table, not the parser.

## Chosen item: `test_string_to_i_signed_minimum`

Change the to_i rewrite from `.to_i(...) { 0 }` to
`.to_i64(...) { 0_i64 }`. Ruby's Integer is the emitter's Int64 throughout, so
this is the width-correct mapping as well as the value-correct one; flags for
whitespace/underscore/prefix/octal are unchanged.

## Result

- Target: DIFF → **PASS** (all 8 lines).
- Manifest changed for 10 programs. All were re-run: the 8 baselined PASSes
  stay PASS, `test_string_match_block` stays BUILDFAIL, and the target is the
  one gain.
- 10-file subset: 9 PASS, 1 BUILDFAIL (unchanged).

## Follow-up

`test_string_inspect_nonprint_unicode` remains DIFF: it needs a CRuby inspect
renderer (`sp_str_inspect`) with Ruby's printable/escape table. That is the
next row in this family.
