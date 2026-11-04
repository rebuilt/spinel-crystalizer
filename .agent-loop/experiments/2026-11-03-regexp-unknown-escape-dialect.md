# 2026-11-03 (14) — the regexp unknown-escape dialect closes the last regexp row (1 DIFF→PASS)

## What was needed

`test_regexp_unsupported_escapes` had eleven escaping differences. Measured
before coding, per construct, in CRuby and in Crystal:

| construct | Ruby | PCRE2 | Spinel engine |
|---|---|---|---|
| `\X` outside a class | grapheme cluster (matched `é` as one) | same | **refused** ("not supported") |
| `\p{Hiragana}` | property | same | **refused** (property not carried) |
| `\p{Word}` | property | **refused** (name unknown) | carried |
| bare `\g`, `\p`, `\P` | the letter | refused | letter |
| `\pL` | literal `pL` | reads property `L` | literal |
| `[\R]`, `[\K]`, `[\X]` | the letter | refused | letter |
| `(?=a\K)` | empty match at 0 | refused | refused |
| `a\Kb =~ "ab"` | 0 (attempt start) | 1 (post-`\K` start) | same as PCRE2 |

## Change

One pass, `cr_re_rewrite_dialect()`, over a `Regexp.new`/`Regexp.compile` STRING
literal (chained after 574's control-escape translation and 575's class
flattening):

- bare `\g` / `\p` / `\P` outside a class and without `{`/`<`/`'` become the
  letter; `[\R]`, `[\K]`, `[\X]` become the letter inside a class;
- `\p{Word}`/`\P{Word}` become `\p{Xwd}`/`\P{Xwd}` (probed: PCRE2 accepts Xwd and
  `[^\p{Xwd}\- \t]` answers Ruby's nil on `"a d_1"`);
- `\K` is dropped inside a look-around (PCRE2 refuses it, Ruby's answer is the
  empty match) and when the regex is the RECEIVER of `=~`/`!~` (Ruby answers the
  matching attempt's start, which is the same search without the `\K`).

The engine guard (573) now distinguishes an ENGINE GAP from a Ruby error: when
masking the constructs PCRE2 carries (`\X` → `.`, `\p{Name}` → `\p{Alpha}`,
`\K` removed) makes the engine compile the pattern, the engine merely lacks them
and the original text is emitted; anything else still raises `RegexpError` with
the engine's own message.

## Result

`test_regexp_unsupported_escapes` is byte-identical to CRuby. Manifest delta is
exactly that one program (the spellings are rare), so the six-program regexp
subset is the whole regression surface: all six PASS, 0 regressions. It is the
last regexp row in the inventory.

Counts at HEAD: PASS **1,515** expected, DIFF 57, 4 rows owed; BUILDFAIL 309.
