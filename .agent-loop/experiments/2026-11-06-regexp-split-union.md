# A regexp `split` on a mutable-String element read from a mixed array

(iteration 769, 2026-11-06)

## Item

The newest run's REFUSED→BUILDFAIL exposure `test_boxed_split_regexp_limit`
(`undefined method 'split' for Int64 (compile-time type is (Int64 | SpStr))`).

## Measurement

`s = [+"a1b22c333d", 1][0]` is emitted through the mutable-string index helper
(`sp_mut_index`), which answers `Int64 | SpStr`; the analyzer types the local
`TY_STRBUF`. All the program's splits use a REGEXP separator (`/\d+/`, `//`,
`r = /,\s*/`), and the existing regexp-split arm requires a definite
`TY_STRING` receiver, so the call fell through to `s.split(...)` on the union.
There is already a union-dispatch model for split with a STRING separator
(per-kind `case`, `sp_ruby_split`, NoMethodError else); the regexp separator
needed the same shape around `sp_regex_split`.

## Change

A regexp `split` (1–2 args, the second an Integer limit) on a receiver whose
emitted value is a union — a `TY_STRBUF` local, or `cr_split_recv_unionish` —
emits a single-evaluation `case` over the receiver: `when String` and
`when SpStr` (as `.to_s`) call `sp_regex_split`, the else arm raises Ruby's
NoMethodError through `SpNamedError`.

## Result

Manifest delta exactly ONE program: `test_boxed_split_regexp_limit`
BUILDFAIL->**PASS**, byte-identical to CRuby (all split forms, limits 2/-1/0,
captures, `//`, and the regexp local). No PASS regression, no new DIFF. Gate
green (`JOBS=12`; manifest PASS, inventory PASS at 32 rows, ledger agree=108
refuse=19 diverge=2). Counts at HEAD expected: **PASS 1,680 / DIFF 32 /
EXITDIFF 2 / BUILDFAIL 237 / REFUSED 7,208**.
