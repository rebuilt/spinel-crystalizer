# 2026-10-27 — `take` on a blockless each_line/char/byte enumerator

Item: `test_string_each_line_enum` (BUILDFAIL, `undefined method 'take' for
String::LineIterator`).

## Measurement

Ruby's blockless `String#each_line` is an Enumerator; `.to_a`, `.first(2)`,
`.take(2)` and `.next` all work over it. Crystal's `String#each_line` returns a
`String::LineIterator`, which has `to_a`/`next` but no `take`; its `first(n)` is
a LAZY iterator (probed: `"x\ny".each_line.first(2)` returns an
`Iterator::FirstIterator`, not an Array), so `take(n)` must be
`first(n).to_a`.

## Change

In the existing `take` arm, a receiver that is a blockless `each_line`/
`each_char`/`each_byte` call emits `.first(n).to_a`. Other receivers keep
`first(n)` (arrays) or their old shape.

## Result

- `test_string_each_line_enum`: BUILDFAIL → PASS (all eight lines, including the
  stored enumerator's two `.next` calls).
- Manifest changed for exactly that one program. Gate green.
