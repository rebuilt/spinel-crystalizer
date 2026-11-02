# String#swapcase: full case mapping, direction from the full downcase

## Hypothesis

`sp_str_swapcase` flips each character with `c.uppercase? ? c.downcase : c.upcase`
on Crystal `Char`s, i.e. SIMPLE one-codepoint case mapping. Ruby's `String#swapcase`
applies FULL case mapping (`"ß".swapcase == "SS"`, `"İ".swapcase == "i̇"`), so the
emitted helper diverges whenever a character's case mapping expands.

## Experiment

`/tmp/exp/case_i`: emit `test/string_case_map_default_i.rb` and diff against CRuby.

```
"İ".swapcase   Ruby "i̇" (105, 204, 135)   emitted "i" (105)
"ß".swapcase   Ruby "SS"                  emitted "ß"
"Straße".swapcase Ruby "sTRASSE"          emitted "sTRAßE"
```

All other lines (upcase/downcase/capitalize/bytes) already agree: Crystal's
String-level `upcase`/`downcase` use full mapping; only the per-Char swapcase
helper does not.

Direction probe over 26 characters (titlecase, ligatures, Greek, Roman numerals):

| char | Ruby | `c.uppercase? ? downcase : upcase` | `t = c.to_s; d = t.downcase; d == t ? t.upcase : d` |
|------|------|-----------------------------------|------|
| ß  | "SS" | "SS" | "SS" |
| İ  | "i̇" | "i̇" | "i̇" |
| ı  | "I" | "I" | "I" |
| ǅ  | "dŽ" | "ǅ" | "ǆ" |
| Ⅰ  | "ⅰ" | "Ⅰ" | "ⅰ" |
| ᾈ  | "ἀΙ" | "ἈΙ" | "ᾀ" |
| ᾀ  | "ἈΙ" | "ἈΙ" | "ἈΙ" |
| ﬀ  | "FF" | "FF" | "FF" |
| ŉ  | "ʼN" | "ʼN" | "ʼN" |
| Σ  | "σ" | "σ" | "σ" |
| ς  | "Σ" | "Σ" | "Σ" |

## Conclusion

The downcase-difference rule reproduces Ruby on every measured character except
two titlecase codepoints (U+01C5 `ǅ`, U+1F88 `ᾈ`), where Ruby maps the first
codepoint down and the rest up. Those are titlecase (Unicode `Lt`) characters:
`Char#uppercase?` is false for them in Crystal, so the old rule left `ǅ` alone
and capitalised `ᾈ` wrongly; the new rule downcases them as a block. Neither is
reproduced exactly, and no corpus program exercises `Lt` under swapcase, so the
residual is recorded as a known limit rather than chased with a table.

Landing the full-mapping helper fixes `test_string_case_map_default_i`
(DIFF → PASS) with no change for ASCII/Latin-1 swapcase, which is every other
`swapcase` program in the corpus.
