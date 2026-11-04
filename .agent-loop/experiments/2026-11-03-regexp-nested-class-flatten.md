# 2026-11-03 (8) — nested character classes in `Regexp.new("<literal>")` are flattened (1 DIFF→PASS)

Second half of iteration 574's dialect rung. `test_regexp_class_open_bracket`
differed on three lines; all three are character-class shapes CRuby reads as a
union and PCRE2 (and, for the collating forms, Spinel's engine) does not.

## Measurement (CRuby, then Crystal on the same pattern)

| pattern | CRuby | Crystal `Regex.new` | Spinel engine |
|---|---|---|---|
| `[[a][b]]` | matches `a`, `b` | accepted, matches nothing | accepted |
| `[a[b]c]` | matches `a`, `b`, `c` | accepted, matches nothing | accepted |
| `[[.ab.]]` | matches `a`, `b` | ArgumentError | refused |
| `[[=ab=]]` | matches `a`, `b` | ArgumentError | refused |
| `[[]]`, `[[]a]` | RegexpError | — | refused |

So a nested `[...]` inside a class is the union of its members in Ruby, a
collating element `[.X.]` and an equivalence class `[=X=]` each contribute their
characters, and a POSIX `[:...:]` keeps its spelling in both engines.

## Change

`cr_re_rewrite_nested_class()` rewrites a pattern that is EXACTLY one character
class (first byte `[`, last byte `]`, no quantifier/anchor around it): the class
is flattened to the union Ruby reads — nested brackets dropped, `[.X.]`/`[=X=]`
spliced in as escaped member characters, POSIX brackets copied verbatim. A
member that would end or re-negate the class is escaped. Anything unbalanced, an
empty nested class (`[[]]`-like) or a failed POSIX scan returns 0: the pattern is
kept as written and keeps its own engine verdict. The engine check then runs on
the flattened text; if that does not compile, the ORIGINAL verdict and message
are reported instead.

## Result

`test_regexp_class_open_bracket` is byte-identical to CRuby (`nested`,
`collating`, `equivalent` were the three differing lines). Manifest delta is
exactly that one program. A probe of eight further whole-pattern class shapes
(`[a[b]c]`, `[[.ab.]]`, `[[=ab=]]`, `[^[a]]`, `[]a]`, `[[[a]]]`, `[[]]`,
`[[]a]`) matches CRuby byte for byte. Subset re-run of the six regexp programs:
5 PASS / 1 DIFF (only `test_regexp_unsupported_escapes`, the unknown-escape
table), 0 regressions.

Residual: a class that is not the whole pattern (`/[[.a.]]+/`) still takes the
engine's verdict, and a control escape inside a flattened class is handled by
the 574 rewrite only when no flattening happened.

Counts at HEAD: PASS **1,509** expected, DIFF 61, 9 rows owed.
