# `Time.iso8601`/`Time.xmlschema` class parsers (1 BUILDFAIL→PASS)

Date: 2026-11-04 (iteration 665)
Item: `STATE.md` frontier (8), the BUILDFAIL frontier — the survey's singleton
`undefined method 'iso8601' for Time.class`
(`test_time_require_alone_stays_native`).

## First measurement

```sh
bin/spinel --target crystal test/time_require_alone_stays_native.rb -S > p.cr
crystal build --release -o p.bin p.cr
# Error: undefined method 'iso8601' for Time.class
```

The instance formats (`t.iso8601`, `t.httpdate`, `t.rfc2822`) are already
emitted through the Time-field arm and `sp_time_iso`/`sp_time_rfc2822`, but the
`require "time"` CLASS parsers (`Time.iso8601(str)`, `Time.xmlschema(str)`) had
no arm — the call went through the generic table and Crystal has no such class
method.

## Change

`cr_call_remap`: `Time.iso8601`/`Time.xmlschema` with one argument and no block,
when the program defines no class method of the name, emits
`Time.parse_rfc3339(<arg>)`. Crystal's RFC 3339 parser reads the same text the
ISO 8601 dialect uses (offsets and fractional seconds included) and keeps the
string's own offset, which is what Ruby answers.

## Validation

* `test_time_require_alone_stays_native` is byte-identical to CRuby (the four
  lines, including `Time.iso8601(...) == t` being true).
* Manifest delta is exactly one program (the target), so nothing else in 9,159
  can move; a 17-program `iso8601`/`xmlschema` subset reports exactly
  `test_time_require_alone_stays_native: BUILDFAIL → PASS` and **0
  regressions** (the 15 REFUSED programs stay refused — their first obstacle is
  elsewhere).
* Gate green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2).

Counts at HEAD: **PASS 1,575 expected / DIFF 32 / BUILDFAIL 278 expected /
REFUSED 7,272**. No inventory row (the target was a BUILDFAIL).

## Residual

`Time.parse` (Ruby's free-form parser) and `Time.rfc2822`/`Time.httpdate` class
parsers are still unhandled; Crystal has no free-form parser and no direct
RFC 2822/HTTP-date readers, so those need their own format strings before they
can be emitted honestly.
