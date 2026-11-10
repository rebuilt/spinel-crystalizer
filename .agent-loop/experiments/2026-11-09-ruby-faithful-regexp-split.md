# 2026-11-09 — Ruby-faithful regexp split, and the direct `match` receiver

Item: M3, iteration 830. Frontier item (2): a Ruby-faithful regexp split, which
was iteration 829's recorded blocker for the second `MatchData | Nil` program
(`test_regexp_empty_iteration_capture`).

## Measured oracle

Ruby's `String#split(regexp, limit)` walks the matches one at a time and, under a
negative limit, keeps the trailing empty fields a zero-width-capable pattern
produces; Crystal's `split` strips every trailing empty field. Probed shapes
(CRuby 4.0.9):

```
"ab".split(/(a?)*/, -1)   ["", "", "b", "", ""]        (Crystal: ["", "", "b"])
"abc".split(/(a?)*/, -1)  ["", "", "b", "", "c", "", ""]
"ab".split(/a*/, -1)      ["", "b", ""]
"ab".split(//, -1)        ["a", "b", ""]
"ab".split(/(?:)/, -1)    ["a", "b", ""]
"aaa".split(/(a)*/, -1)   ["", "a", ""]
"ab".split(/(|a)*/, -1)   ["a", "", "b", "", ""]
"a,b,,c".split(/,/, -1)   ["a", "b", "", "c"]
"a,b,,c".split(/,/, 2)    ["a", "b,,c"]
```

The C backend already reproduces this (`lib/sp_re.c`'s `sp_re_split_limit`), so
the algorithm was ported: field walk with the zero-width rule (advance one
whole character, skip a zero-width match at the current field start), capture
splicing with unmatched optional groups skipped, the positive-limit field cap,
the trailing field (kept when `limit != 0`), and the default-limit strip.

Crystal API notes found while prototyping: `Regex#match(str, pos)` takes a
CHARACTER index, so the byte walk uses `Regex#match_at_byte_index(str, byte)`;
`MatchData#byte_begin(n)` raises for a non-participating group, so the splice
tests `m[n]?.nil?` first.

## Change

- `sp_regex_split` (gated on `uses_regex_split`) is the ported algorithm plus a
  `sp_re_charlen` byte-length helper; the old thin `String#split` wrapper is
  gone.
- `cr_call_tail_is_match` becomes `cr_call_maybe_matchdata`, which also accepts
  a direct builtin `match` call (argc>=1, no block), so
  `"a".match(/(a?)*/).begin(1)` asserts `.not_nil!` like its user-method
  sibling from iteration 829.

## Result

`test_regexp_empty_iteration_capture` BUILDFAIL→**PASS**, byte-identical to
CRuby (all 15 lines; the hand-patched probe matched before landing).
`test_regexp_split_compat` (16 shapes, a baselined PASS) and
`test_poly_match_interp_pattern_user_claimed` still pass. Manifest delta is
22 programs (every `uses_regex_split` user plus every `match`-receiver user);
all 22 re-ran: 20 PASS held, 2 BUILDFAILs held
(`test_invalid_utf8_split_one_and_setbyte`, `test_regexp_unicode_escape`), the
target the only transition. No PASS regression, no new DIFF.

Counts at HEAD: PASS **1,744**, DIFF 32, EXITDIFF 2, BUILDFAIL **198**, REFUSED
7,183 (9,159 programs).
