# 2026-10-27 — each_byte/each_codepoint/each_char/each_line on a union receiver

- Date: 2026-10-27 (iteration 5 / loop 154)
- Item: `undefined method 'each_byte' for Int64 (Int64 | String)` (2 programs:
  `test_poly_each_byte`, `test_container_read_blockless_enumerator`).
- Shape: the receiver is only known to be a String at run time (`pick(f, s)` /
  a mixed pair), so the emitted type is a union and Crystal has no each_byte on
  the Integer arm.

## Change

A zero-argument `each_byte`/`each_codepoint`/`each_char`/`each_line` on a
poly/union receiver routes through `sp_each_byte`/`sp_each_codepoint`/
`sp_each_char`/`sp_each_line`: the String arm answers the byte/codepoint/one-char
String/line-with-terminator Array (matching what the blockless Enumerator is used
for: `to_a`, `sum`, `reduce`, `map`), and any other type raises Ruby's
NoMethodError. A block runs over that Array (`.each` + the block).

## Result

```
test_poly_each_byte  BUILDFAIL -> PASS
```

`test_container_read_blockless_enumerator` still fails, now on
`undefined method 'chars' for Int64`: its `text` is a multiple-assignment target
from a mixed pair (`i, text = pair`), so the analyzer says String while the
emitted type is a union and the pre-existing each_char arm emits `.chars` on the
union. That needs the emitted-union fact on a masgn target (a follow-up).

Manifest changed for 4 programs; the other 3 stay BUILDFAIL. Expected corpus:
**PASS 975 (from 974), BUILDFAIL 309**, adopted baseline still 918.
