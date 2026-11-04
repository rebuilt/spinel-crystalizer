# 2026-11-03 (19) — a Struct index miss carries CRuby's message (1 DIFF→PASS)

## The row

`test_struct_index_dynamic` asked for four struct reads' errors:

```
(s[-9] rescue $!.message)   CRuby "offset -9 too small for struct(size:2)"
(s[ 9] rescue $!.message)   CRuby "offset 9 too large for struct(size:2)"
(s[:zz] rescue $!.message)  CRuby "no member 'zz' in struct"
(s[9] = v)                  (the write form has the same texts)
```

The synthesized Struct `[]`/`[]=` raised `IndexError.new("bad index")` and
`NameError.new("no member")`. Probed against CRuby (ruby 4.0.6): the four read
and four write forms agree, the arithmetic included (`offset #{key}` is the
ORIGINAL index, not the one shifted by the member count, and the bound tests are
`key < -size` / `key >= size`).

## Change

The generated Struct/Data `[]` and `[]=` arms now write CRuby's texts:

- Symbol/String miss: `no member '#{key}' in struct`
- Int below `-size`: `offset #{key} too small for struct(size:N)`
- Int at/above `size`: `offset #{key} too large for struct(size:N)`

The bound check splits in two so each side names its own offset; `key` (not the
negative-adjusted `i`) is what the message quotes.

## Result

`test_struct_index_dynamic` is byte-identical to CRuby. The manifest delta is 49
programs (every emitted program with a Struct/Data class, since the methods are
generated per type); all 49 were re-run through the corpus harness: 31 PASS stay
PASS, 18 stay BUILDFAIL, and the only transition is the target **DIFF→PASS**. 0
regressions.

Counts at HEAD: PASS **1,520** expected, DIFF 54, BUILDFAIL 307. Owed at the next
adoption: REMOVE the `test_struct_index_dynamic` row.
