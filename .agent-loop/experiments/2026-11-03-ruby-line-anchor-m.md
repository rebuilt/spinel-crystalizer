# 2026-11-03 (35) — an anchored regex literal takes PCRE2's `m` (1 DIFF→PASS)

## The row

`test_regexp_pike_capture_and_bol`'s last block covers CRuby's line anchors; one
line differed:

```ruby
p("a\nb\n".scan(/^/).size)   # CRuby 2, ours 1
p("a\nb".scan(/^./))         # CRuby ["a", "b"], ours ["a"]
```

Ruby's `^`/`$` are ALWAYS line anchors (`\A`/`\z` are the absolute ones), while
PCRE2's `^`/`$` are the string ends unless the MULTILINE option is on. Probed:
`/^/m` in Crystal matches line starts like Ruby (`"a\nb\n"` → 2, no spurious
match at the very end), and `\A` is unaffected by `m`.

## Change

`cr_regex_has_line_anchor()` scans a literal pattern (skipping `\` escapes and
character classes) for `^` or `$`; the literal emission appends `m` when it finds
one (or when Ruby's /m bit is set, which was already mapped). A literal without
anchors keeps its exact spelling, so the blast radius is only programs whose
regex literals use `^`/`$`.

Ruby's `/m` is DOTALL and Crystal has no `s` flag (probed: "unknown regex
option: s"), so that mapping is unchanged and out of scope here.

## Result

`test_regexp_pike_capture_and_bol` is byte-identical to CRuby. The manifest delta
is 8 programs; all were re-run through the corpus harness: 7 keep their PASS and
the target goes **DIFF→PASS** — 0 regressions.

Counts at HEAD: PASS **1,526** expected, DIFF 48, BUILDFAIL 307. Owed at the next
adoption: REMOVE the `test_regexp_pike_capture_and_bol` row.
