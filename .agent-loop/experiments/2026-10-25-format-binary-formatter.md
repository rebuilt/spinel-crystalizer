# 2026-10-25 — `format_binary` needs a formatter port, not an arm

- Date: 2026-10-25 (iteration 33)
- Corpus key: `test_format_binary` (printf-unsupported / fixable)
- Hypothesis: one `%b` emitter arm can close it.
- Cheapest discriminating test: inventory what the 53 lines exercise, and what
  the emitter/runtime already provide.

## Evidence

Emitted today: Crystal's own `sprintf` / `String#%`. The first three basics
match (`%b` of 10/0/1); then `%B` raises
`Malformed format string - %'B'`. The test covers:

- width (`%5b`, `%08b`, `%-8b|`), precision (`%.8b`, `%10.8b`, `%.100b`),
- flags `+`, space, `#`, `-`, `0`, including `%+08b`, `%#010b`, `%#.8b`,
- the `0b`/`0B` prefix (omitted for zero),
- negatives: two's-complement `..` notation with sign-bit zero padding
  (`%010b` of -5 is `..11111011`) versus signed magnitude when `+`/space is
  given (`%+b` of -5 is `-101`),
- routing through multi-directive formats (`"%b and %b" % [5, 6]`, `"v=%b"`),
  `format(...)` and `sprintf(...)`.

The C backend has the complete algorithm in `lib/sp_cold.c`
(`sp_fmt_binary`, `sp_fmt_binary_big`, `fmt_binary_emit`): parse the flags/
width/precision, build the digit body (two's complement or magnitude), then
apply precision, prefix, sign and width. Crystal's formatter cannot be patched
per directive without also rewriting `%B`/flags/precision and mixed strings.

## Conclusion: reclassify structural, park in BLOCKERS

A single-directive helper would leave the mixed-format lines failing, so the
row needs a real `sp_sprintf` port (walk the format string, delegate non-binary
directives, port the three C functions). That is a formatter subsystem, not a
one-arm fix. The row is now `printf-unsupported / structural`; `BLOCKERS.md`
carries the port as the unblock. No source changed.
