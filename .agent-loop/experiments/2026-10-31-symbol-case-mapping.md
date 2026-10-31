# Symbol case mapping has no Crystal form (iteration 339)

## Finding

`test_symbol_inspect_nonascii` ends with `p :café.upcase` and BUILDFAILs on
`undefined method 'upcase' for Symbol`. Ruby's `Symbol#upcase`/`downcase`/
`capitalize`/`swapcase` answer a SYMBOL.

The obvious mapping (`sym.to_s.upcase.to_sym`) does not exist: Crystal's
Symbols are compile-time only — probed, `"abc".to_sym` and `Symbol.new("abc")`
are both undefined methods. The emitter already refuses `to_sym`/`intern` on a
non-Symbol receiver for exactly this reason ("Crystal cannot create a Symbol
from a run-time String").

## Change

Four entries in `cr_missing_method`'s table name the construct instead of
letting Crystal reject the emitted `.upcase`:

```
method 'upcase' is not available on this receiver (Crystal cannot create a
Symbol at run time (symbols are compile-time))
```

## Result

Manifest delta is exactly one program: `test_symbol_inspect_nonascii`
BUILDFAIL→**REFUSED**. BUILDFAIL 326→325, REFUSED 6,303→6,304, PASS and DIFF
unchanged. Expected at HEAD: **PASS 1,242**, DIFF 66, BUILDFAIL 325,
REFUSED 6,304.
