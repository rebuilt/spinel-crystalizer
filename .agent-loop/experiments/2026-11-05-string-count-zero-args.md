# A zero-argument `String#count` raises Ruby's ArgumentError (corpus-neutral, probe-verified)

Date: 2026-11-05 (iteration 680)
Item: the zero-argument `String#count` hazard found while probing
`test_poly_string_count_object_count` (frontier 9's neighbourhood).

## Finding

Crystal's own `String#count` does not COMPILE with no arguments — the stdlib
body calls `in_set?()` and the compiler rejects it
(`wrong number of arguments for 'Char#in_set?' (given 0, expected 1+)`, raised
inside `/usr/share/crystal/src/string.cr`). Ruby raises
`ArgumentError: wrong number of arguments (given 0, expected 1+)` at run time.
So every `"…".count` with no argument was a compiler-crash-shaped BUILDFAIL.

## Change

The existing 0-argument `count` arm (Array/Hash/Range → `.size`) gained the
String/mutable-String case: emit
`(raise ArgumentError.new("wrong number of arguments (given 0, expected 1+)"))`,
exactly Ruby's class and text. Probe:

```ruby
begin; p "ab".count; rescue => e; p e.class, e.message; end
```
emits and prints `ArgumentError` / `"wrong number of arguments (given 0, expected
1+)"` — byte-identical to CRuby.

## Validation

* Manifest delta: **zero programs** — the corpus's zero-argument `count` sites all
  sit on POLY/union receivers (whose String arm still needs the per-kind
  dispatch, `test_poly_string_count_object_count`), so the arm is not exercised by
  a corpus program today. It is kept anyway because it removes a real
  mistranslation (a compiler crash for a construct Ruby answers at run time) and
  is verified by the probe.
* Gate green (`JOBS=12`; manifest PASS, inventory PASS at 32 rows, ledger
  agree=107 refuse=19 diverge=2).

Counts unchanged: **PASS 1,586 expected / DIFF 32 / BUILDFAIL 272 expected /
REFUSED 7,267**.
