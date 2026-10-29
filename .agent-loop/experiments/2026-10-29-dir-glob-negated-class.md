# `Dir.glob` `[!...]` classes are negations (DIFF→PASS)

Date: 2026-10-29 (iteration 261)
Frontier item: the DIFF scan's two-line entries; `test_dir_glob_patterns`
answered `[]` for `a/[!x]/mid.rs` where CRuby answers `["a/b/mid.rs"]`.

## Probe

```
ruby:    Dir.glob("a/[!x]/mid.rs") => ["a/b/mid.rs"]   # [!..] is a NEGATED class
         Dir.glob("a/[^x]/mid.rs") => ["a/b/mid.rs"]   # so is [^..]
crystal: Dir.glob("a/[!x]/mid.rs") => ["a/x/mid.rs"]   # `!` is a literal member
         Dir.glob("a/[^x]/mid.rs") => ["a/b/mid.rs"]
```

So Crystal's glob reads `[!x]` as the SET {`!`, `x`}; Ruby reads both spellings as
negation. The pattern reaches `Dir.glob` as a value (the test routes it through
`def g(pat)`), so a literal-only rewrite at the call site cannot fire.

## Fix

The `Dir.glob` arm now calls a conditional helper `sp_glob(pattern)` which
rewrites a class-opening `[!` to `[^` (skipping escaped characters and their
backslash) and then delegates to `Dir.glob(...).sort`. Ruby's own answer for the
two spellings is identical, so the rewrite is exact for every pattern; escapes
are preserved because a `\[` never opens a class.

## Measurement

Manifest delta is seven programs: `test_dir_glob_patterns` **DIFF → PASS**; the
three baselined PASSes that call `Dir.glob` (`test_crystal_stdlib_remaps`,
`test_dir_glob_recursive`, `test_dir_methods`) still PASS; the other DIFF and two
BUILDFAILs are unchanged. 0 PASS lost.

Expected at HEAD: **PASS 1,123**, DIFF 65, BUILDFAIL 323, REFUSED 6,426. The
`test_dir_glob_patterns` inventory row goes stale and must be removed at the next
adoption.
