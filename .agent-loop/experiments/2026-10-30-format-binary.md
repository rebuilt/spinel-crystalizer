# Ruby's `%b`/`%B` binary conversion (iteration 301)

## Hypothesis

`test_format_binary` (a DIFF) pins CRuby's binary conversion: `%B` uppercase, and
the two's-complement ".." notation for negatives, which Crystal's `sprintf`
rejects (`Malformed format string - %'B'`) or answers differently (`-101`).

## Probe

I wrote the formatter standalone and diffed it against CRuby over the test's 49
cases (all widths/flags/precisions, positives, negatives, `%#`, `%+`, space,
zero-pad, left-justify, precision 0/64/100/128, `Int64::MIN` guard). One rule
came out of the diff: with `#` the zero-pad width excludes the `0b` prefix
(`"%#010b" % -5` is `0b..111011`, not `0b..11111011`). After that: 0 diffs.

## Change

- `sp_fmt_bin(v, flags, width, prec, upper)` (conditional prelude) reproduces
  Ruby's conversion: positive digits, precision = minimum digits (and the `0`
  flag is ignored when a precision is given), `+`/space signs, `0b` prefix
  (omitted for zero), width padding with spaces or zeros; for a negative
  WITHOUT a sign flag, the two's-complement pattern with a leading `..`, with
  precision/zero-pad sign-extending the digits with 1s; for a negative WITH a
  sign flag, `-` plus the magnitude digits.
- The emitter rewrites a LITERAL format's binary directives to `%s` and passes
  `sp_fmt_bin(...)` for each, in `format`/`sprintf` and in `String#%` (whose
  literal-array argument supplies one value per directive). A non-literal
  format, a `*` width, a directive/argument count mismatch or a String
  argument keeps the existing path.

## Result

The manifest delta is exactly one program:

```
DIFF -> PASS  test_format_binary
```

No PASS lost; the ledger and the full gate are green. Its inventory row goes
stale at the next re-baseline. Expected at HEAD: **PASS 1,198**, DIFF 56,
BUILDFAIL 329, REFUSED 6,354.
