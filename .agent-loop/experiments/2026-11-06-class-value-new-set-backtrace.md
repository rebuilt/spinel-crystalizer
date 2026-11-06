# `.new(message)` on a class VALUE, and `set_backtrace`

(iteration 791, 2026-11-06)

## Item

`test_poly_set_backtrace` (`undefined method 'new' for SpClassName`): a method
that builds an exception from a class VALUE (`klass.new msg`,
`ne.set_backtrace bt`), called once with `e.class` (an `SpClassName`) and once
with the `RuntimeError` metaclass.

## Measurement

The method's parameter is a Crystal union `RuntimeError.class | SpClassName`;
both arms must answer `.new(msg)`, and the SpClassName arm needs a
constructor-by-NAME. `set_backtrace` has no Crystal counterpart (the emitter's
Exception reopen exposes the Ruby-shaped backtrace through `sp_bt`).

## Change

- A pre-scan flags `.new(msg)` calls on a receiver whose static type is
  `TY_CLASS` and which is NOT a class constant (a computed class value: a
  local, ivar, `.class`, a call — the ordinary `Foo.new(x)` constructor is not
  this shape), plus `set_backtrace` calls.
- A gated `class SpClassName; def new(msg : String | SpStr) : Exception` answers
  the constructor by name: the native Crystal exceptions construct directly,
  every user exception class constructs its emitted class, and any other Ruby
  name becomes the gated `SpNamedError` (the pre-scan turns that on).
- A gated `class Exception; def set_backtrace(bt : Array(String)) : Nil`
  records `sp_bt`, so `backtrace` later answers the set trace.

## Result

Manifest delta 6 programs, all re-run: `test_poly_set_backtrace`
BUILDFAIL->**PASS**, byte-identical to CRuby (`[ArgumentError, "boom",
["a:1", "b:2"]]` and `[RuntimeError, "x", ["c:3"]]`); the other five held
(the `Foo.new(x)` constructor shape is deliberately excluded). No PASS
regression, no new DIFF. Gate green (`JOBS=12`; manifest PASS, inventory PASS at
32 rows, ledger agree=108 refuse=19 diverge=2). Counts at HEAD expected: **PASS
1,705 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 222 / REFUSED 7,198**.
