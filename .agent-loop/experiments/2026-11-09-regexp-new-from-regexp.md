# 2026-11-09 — Regexp.new(regexp) copies the source and flags (+2 PASS)

## Hypothesis

Iteration 823's exposure `test_regexp_new_from_regexp_source` fails because the
one-argument `Regexp.new` arm emits `Regex.new(<arg>)`, and Crystal's
constructor takes a `String`, not a `Regex`. Ruby's `Regexp.new(regexp)` makes a
copy: same source, same flags. `test_regexp_compile_regexp` has the same shape
via `Regexp.compile(/ab/i)` and was a BUILDFAIL.

## Measurement

CRuby's rule for a Regexp source (probed): the copy keeps the source's options;
an explicit second argument's flags are IGNORED (with a warning). Crystal:
`Regex#source` returns the pattern verbatim (a NUL-bearing source keeps its
bytes; `bytesize` 3 for `"a\0b"`), `Regex#options` is the same enum, and
`Regex.new(shape.source, shape.options)` matches identically. `Regex#casefold?`
has no Crystal counterpart; `options.ignore_case?` is the same question.

## Change

- `cr_emit_call_special`: a one-argument `Regexp.new`/`compile` whose argument's
  analyzer type is `TY_REGEX` emits a single-evaluation temp copy
  `(begin __sp_rxN = <arg>; Regex.new(__sp_rxN.source, __sp_rxN.options) end)`
  — the argument is evaluated once (the test counts its side effects).
- `Regexp#casefold?` on a `TY_REGEX` receiver emits `.options.ignore_case?`.

## Result

Manifest delta is exactly 2 programs; a targeted corpus run reports both PASS:

- `test_regexp_new_from_regexp_source` BUILDFAIL→**PASS** (NUL source, flags,
  single evaluation)
- `test_regexp_compile_regexp` BUILDFAIL→**PASS**

No PASS regression, no new DIFF.

## Conclusion

Land. Counts at HEAD: PASS **1,738**, DIFF 32, EXITDIFF 2, BUILDFAIL 201,
REFUSED 7,186.
