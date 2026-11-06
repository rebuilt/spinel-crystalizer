# Parenthesised assignment values feed the mutable-String scans (iteration 733,
2026-11-05)

## Item

STATE frontier #1: the mutable-String VALUE model. First bounded slice: the
BUILDFAIL cluster whose call passes an SpStr to a parameter the analyzer typed
`String` — `test_paren_call_fresh_string_value` and
`test_strbuf_write_as_arg`, plus one REFUSED program.

## Measurement

```
def pair(a, b) = "#{a}/#{b}"
r = (k += 1; pair(x = +"l", y = +"r"))
x << "1"
```
emitted `pair((x = SpStr.wrap("l")), (y = SpStr.wrap("r")))` against
`def pair(a : String, b : String)`:

```
Error: expected argument #1 to 'pair' to be String, not SpStr
```

`cr_scan_spstr_params` (the pre-pass that widens a String parameter to
`String | SpStr`) asks `cr_scan_is_spstr` about each argument node. That walk
already looked through a ParenthesesNode but not through the
StatementsNode/LocalVariableWriteNode pair a parenthesised binding produces, so
`(x = +"l")` was not seen as an SpStr even though the statement emitter has
long accepted that exact value shape (iteration 489).

## Change

`cr_scan_is_spstr_d` now answers through a `StatementsNode` (its last
statement is the sequence's value) and through a `LocalVariableWriteNode` (the
binding answers its value). Two cases, no other behaviour.

## Result

Manifest delta exactly 3 programs, all gains, byte-identical to CRuby:

- `test_paren_call_fresh_string_value` BUILDFAIL→**PASS**
- `test_strbuf_write_as_arg` BUILDFAIL→**PASS**
- `test_string_inline_yield_sequence_tail` REFUSED→**PASS**

No PASS regression, no new DIFF. Gate green (manifest PASS, inventory PASS at
32 rows with the one stale `display` row, ledger agree=108 refuse=19
diverge=2). Counts at HEAD expected: **PASS 1,634 / DIFF 31 / EXITDIFF 2 /
BUILDFAIL 263 / REFUSED 7,229**.
