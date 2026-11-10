# 2026-11-09 — Regexp.linear_time?, #encoding and #fixed_encoding? (+2 PASS)

## Hypothesis

Two of the five remaining `Regexp`-constant refusals need only introspection, not
`$~` tracking: `test_regexp_linear_time_value` (6 lines of
`Regexp.linear_time?`) and `test_regexp_encoding_introspection`
(`#encoding`, `#fixed_encoding?`, `Regexp.linear_time?`). Both are pure
functions of the pattern source.

## Measurement (CRuby 4.0.9)

- `Regexp.linear_time?` is true unless the pattern holds a backreference
  outside a character class; `\1`..`\9` and `\k<name>`/`\k'name'` count, while
  the same text inside `[...]` is octal/literal and stays linear. It accepts a
  RegExp or a String; a non-convertible argument is
  `TypeError: no implicit conversion of Integer into String`.
- `#encoding`: ASCII-only source → `US-ASCII`, valid multibyte UTF-8 →
  `UTF-8`, invalid UTF-8 → `ASCII-8BIT`. `#fixed_encoding?` is true for
  everything but `US-ASCII`. `Encoding#inspect` renders `#<Encoding:US-ASCII>`,
  `#to_s`/`#name` the bare name.

## Change

- `cr_emit_call_special`: `Regexp.linear_time?(x)` with a Regex/String/SpStr
  argument emits the gated `sp_re_linear_time?`; a `Regex` source's flags and
  rendering are untouched.
- `Regexp#encoding` / `#fixed_encoding?` on a `TY_REGEX` receiver emit
  `sp_re_encoding` / `sp_re_fixed_encoding?` (gated).
- Prelude: `sp_re_linear_time_src?` scans the source (escape-aware,
  character-class aware); `SpEncoding` carries the name with Ruby's inspect/to_s;
  `sp_re_encoding_src` classifies by `valid_encoding?` and a byte scan, and
  `sp_re_fixed_encoding?` is `name != "US-ASCII"`.

## Result

Manifest delta is exactly 3 programs; a targeted corpus run reports:

- `test_regexp_linear_time_value` REFUSED→**PASS**
- `test_regexp_encoding_introspection` REFUSED→**PASS**
- `test_regexp_literal_encoding_options` keeps BUILDFAIL; its next seam is
  `Regexp::FIXEDENCODING`/`Regexp::NOENCODING` (not in the option remap).

Both targets are byte-identical to CRuby. No PASS regression, no new DIFF.

## Conclusion

Land. Counts at HEAD: PASS **1,741**, DIFF 32, EXITDIFF 2, BUILDFAIL 201,
REFUSED 7,183.
