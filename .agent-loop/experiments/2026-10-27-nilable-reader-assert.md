# 2026-10-27 — a nilable attr_reader answers T?: assert at the call site

Item: `test_inference_method_set` (`undefined method 'x' for Nil`,
`(Block | Nil)` at `c.block.x`).

## Measurement

`class Cell; attr_reader :x, :block; def initialize; @x = 0; end; end` never
assigns `@block`, so the declaration is nilable (`@block : Block?`) and the
generated reader answers `Block?`. `c.block.x` then fails to compile in Crystal,
while Ruby raises NoMethodError only if the value IS nil (the program assigns it
before reading).

## Change

`cr_recv_nilable_reader` recognises a zero-argument CallNode that is a generated
attr_reader (walking the `readers[]` list up the emitted parents) whose ivar is
registered in `nilable_ivars`, and `cr_emit_recv` asserts `.not_nil!` for it in a
nil-intolerant position — the same treatment ivar reads locally already get.

## Result

- `test_inference_method_set`: BUILDFAIL → PASS.
- Manifest changed for exactly that one program (the reader walk is otherwise
  unused), so the blast radius is one file. Gate green.
