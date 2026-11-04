# 2026-11-03 (36) — `String#split` on a REGEXP separator gets CRuby's field rules (1 DIFF→PASS)

## The row

`test_regexp_split_compat` differed on seven of its sixteen lines, all with a
regex separator:

| call | CRuby | Crystal `String#split(re)` |
|---|---|---|
| `"a1b2c3".split(/(\d)/)` | `["a","1","b","2","c","3"]` | keeps the trailing `""` |
| `"a1b2c3".split(/(\d)/, -1)` | `[…, ""]` | `["a1b2c3"]` (no split) |
| `"a,b,,".split(/,/)` | `["a","b"]` | `["a","b","",""]` |
| `"a,b,,".split(/,/, -1)` | `["a","b","",""]` | `["a,b,,"]` (no split) |
| `"abc".split(//, -1)` | chars + `""` | `["abc"]` |
| `"".split(//)` / `"".split(/,/)` | `[]` | `[""]` |

Probed: Crystal's `split(re, 0)` and `split(re, -1)` do not split at all, while
`split(re)` (no limit) SPLITS and keeps the trailing empty; `split(re, n)` with a
positive `n` agrees with Ruby.

## Change

A gated helper `sp_regex_split(s, re, limit = nil)` mirrors CRuby:

- an empty subject answers `[]`;
- a positive limit keeps Crystal's own `split(re, limit)` (which agrees);
- a negative limit uses Crystal's no-limit split (trailing empties kept) and
  appends `""` for a zero-width pattern (`//` splits into characters);
- the default (0) takes the no-limit split and pops trailing empty fields.

The emitter routes `String#split` with a REGEX separator and an Integer-or-absent
limit through it.

## Result

`test_regexp_split_compat` is byte-identical to CRuby. Manifest delta is 6
programs; all re-run through the corpus harness: 5 keep their verdicts (4 PASS, 1
DIFF) and the target goes **DIFF→PASS** — 0 regressions.

Counts at HEAD: PASS **1,527** expected, DIFF 47, BUILDFAIL 307. Owed at the next
adoption: REMOVE the `test_regexp_split_compat` row.
