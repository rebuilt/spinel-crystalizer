# 2026-11-03 (7) — Ruby control escapes in `Regexp.new("<literal>")` are rewritten to the byte they name (1 DIFF→PASS)

Iteration 573 left `test_regexp_control_escape` DIFF on two lines. STATE called
it an engine gap; the probe says otherwise: Spinel's engine reads `\C-A` and
`\c\n` exactly as CRuby's Onig does. The divergence is at the OTHER end — the
emitted program hands the same text to Crystal's PCRE2.

## Measurement

Crystal's own compiler, on the patterns the test builds:

| pattern | Crystal `Regex.new` |
|---|---|
| `\cA` | accepted (0x01) |
| `\C-A` | **ArgumentError** |
| `\c\n` | accepted, but a control of `\`+`n` (matched nothing where Ruby matched the newline) |
| `[\cA]` | accepted |

And Spinel's engine (`sp_re_literal_error`) accepts all four, so 573's guard
does not fire and the emitted program is `Regex.new("\\C-A")` — which is the
ArgumentError the test printed. Exactly ONE corpus program passes `\c`/`\C-`
inside a `Regexp.new` literal (`test/regexp_control_escape`), so a rewrite moves
one program's emission.

## Change

`cr_re_rewrite_control()` walks the literal pattern (skipping `\\` pairs) and
replaces each RECOGNIZED `\cX` / `\C-X` with the byte it names: `X & 0x1f`,
with `\c?` = DEL and a `\` in the X position opening its own escape from the
same small table the engine's `parse_control_escape` uses (`\n \t \r \f \v \a \e
\b \\`). An unrecognized X (octal, hex, multi-byte) returns 0 and the caller
keeps the pattern as written. The engine check runs FIRST on the original
pattern, so a rejected pattern still raises `RegexpError` with the original
text (`\M-\C-a` keeps `/\\M-\\C-a/` in its message).

## Result

`test_regexp_control_escape` is byte-identical to CRuby; its two bad lines were
`new-C-A` (ArgumentError → 0) and `new-c-esc` (`\c\n`, nil → 0). Manifest delta
is exactly that one program; the other five regexp programs from 573 keep their
verdicts (`test_regexp_class_open_bracket` and `test_regexp_unsupported_escapes`
stay DIFF: `\X`, `\K`, bare `\p`, `[a[b]]`/`[.x.]` are separate dialect gaps).
Subset re-run: 4 PASS / 2 DIFF versus an all-DIFF baseline, 0 regressions.
Counts at HEAD: PASS **1,508** expected, DIFF 62, 8 rows owed.
