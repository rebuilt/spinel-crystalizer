# A mutable-String handle per yielded `each_char`/`each_line` value

Date 2026-11-10 (iteration 881). Frontier: STATE's `## NEXT` item — the
mutable-String shared handle model, whose named slice is the `each_line` shape
and iteration 877's two refusals.

## Hypothesis

`test/each_line_param_shared_handle` is refused only because a String-iterator
block hands its yielded value to a user object (`part << line`) that keeps it
and mutates it later (`part.lines[0] << "!"`). Ruby's String is mutable and the
mutation is visible through the stored reference; Crystal's String is immutable.
If the arms yield a FRESH `SpStr` per value and the callee's parameter is
emitted `String | SpStr`, the program should agree with CRuby.

## Probe 1 (emission only)

The first version changed only the arms (`sp_each_char_mut`/`sp_each_line_mut`
yielding `SpStr.new(...)`). Emitted `test/each_line_param_shared_handle` then
failed to build:

```
Error: expected argument #1 to 'Part#<<' to be String, not SpStr
```

The callee `Part#<<(line : String)` was annotated from the analyzer's block
element type (String), so the mutable handle could not enter it.

## Probe 2 (the missing half)

`cr_scan_is_spstr` (`cr_scan_is_spstr_d`'s `LocalVariableReadNode` arm) is what
marks a callee parameter `String | SpStr` at a call site. Teaching it that a
read of the single parameter of an escaping `each_char`/`each_line` block is a
mutable String (`cr_read_is_escaping_str_iter_param`) widens `Part#<<` to
`String | SpStr`; `sp_box(v : SpValue::Raw)` accepts the union and
`sp_shovel_boxed` appends in place to the boxed SpStr, so the identity survives.

Result: byte-identical to CRuby on both `p` lines.

## Change

- `cr_block_escapes_param(g, blk)`: this block's single parameter is an
  argument of a call on a user object (mirrors the existing pre-scan, per
  block).
- `cr_read_is_escaping_str_iter_param`: the read is that parameter, the block
  is the block of an `each_char`/`each_line` call on a `TY_STRING`/`TY_STRBUF`
  receiver, and the program does not reopen `class String`.
- The definite-String `each_line`/`each_char` block arms use the gated
  `sp_each_line_mut`/`sp_each_char_mut` helpers (`uses_str_iter_mut`) when the
  block escapes its parameter; a used position keeps the `tap` wrapper, and the
  existing `break` refusal stays.

## Result

`test/each_line_param_shared_handle` REFUSED→**PASS**, byte-identical to CRuby.
Manifest delta is exactly that one program, so no baselined PASS can move; the
gate is green (manifest PASS, inventory PASS at 32 rows, ledger
agree=109 refuse=18 diverge=2). A 19-program `each_line`/`each_char` subset
re-ran with 5 PASS and 14 REFUSED, 0 regressions.

## Residual (the rest of the model)

The yielded handle is still a per-value COPY of an immutable source, and the
`String`/`SpStr` split is still observable wherever a container mixes them
(mixed-container element reads, the `Hash#[]=` and `copy_from` clusters). This
slice only makes a yielded String *escapable*; one-handle-per-value remains the
larger item.
