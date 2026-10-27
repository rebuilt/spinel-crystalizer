# 2026-10-27 — Regexp.union refused by name

Item: `undefined method 'union' for Regexp.class`
(`test_regexp_union_interpolated_beside_class_value`).

## Measurement

Ruby's `Regexp.union("a.", /b1/)` answers `/a\.|(?-mix:b1)/`: a Regexp argument
is wrapped in a `(?-mix:)` group in the resulting source. Crystal's
`Regex.union` renders `/a\.|b1/`, and there is no `Regexp` class object at all
(`is_a?(Regexp)`, `klass = Regexp`).

The class table already carries a `Regexp` refusal, but it cannot fire here: the
program reopens `class Regexp`, and the table's "a user class shadows the
stdlib name" check suppresses it, so the call was emitted raw.

## Change

`cr_missing_method` names `Regexp.union` before the shadow check:
"Regexp.union builds a Ruby-flavoured source ((?-mix: groups); Crystal's
Regex.union renders differently, and there is no Regexp class object)".

## Result

- `test_regexp_union_interpolated_beside_class_value`: BUILDFAIL → REFUSED
  (line 10).
- Manifest moves exactly that one program; re-run REFUSED. Gate green.
