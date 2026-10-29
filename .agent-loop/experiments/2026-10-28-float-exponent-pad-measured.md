# 2026-10-28 — the Float exponent pad: right diagnosis, too invasive to land

## Diagnosis (measured)

A probe of nine representative floats (`5.0e-7`, `0.0015`, `1.0e20`, `1.0e-20`,
`123456789.0`, `1.0/3`, `0.1+0.2`, `-0.0`, `1.0`) shows **exactly one**
difference between CRuby and Crystal:

```
< 5.0e-07
> 5.0e-7
```

Ruby pads a one-digit exponent to two digits; Crystal does not. Everything else
(the shortest round-trip digits, `1.0e+20`, `-0.0`) already agrees.

## What was built

A `SpFlt` wrapper whose `to_s`/`inspect` pads the exponent, applied to a Float
typed argument of `p`/`puts`/`print`/`pp` (`struct SpFlt` + `SpFlt.new(expr)` at
the render sites, conditionally appended). The nine-float probe then matched
Ruby byte-for-byte.

## Why it is not landed

The analyzer types an expression as `TY_FLOAT` even when its *emitted* type is
`Float64 | Nil` (an out-of-range array read, `a[9]?`), so `SpFlt.new(nilable)`
does not compile. Making the field `Float64?` and rendering nil as `"nil"` fixed
many, but re-running the 47 baselined-PASS programs whose emission the change
touched still showed **10 BUILDFAIL regressions**
(`test_empty_array_pop_shift_minmax_nil`, `test_inject_symbol_variable`,
`test_issue_3181`, …).

The change also cannot reach a float nested in a container (`p [1.5]` goes
through `Array#inspect`), so it would be a partial fix even when it compiles.

Reverted (`git checkout src/codegen_crystal.c test/crystal_emission_manifest.txt`;
`bin/spinel` rebuilt). Counts unchanged: PASS 1,042 adopted (1,047 expected at
HEAD), DIFF 71, BUILDFAIL 317, REFUSED 6,502.

## Note for the next attempt

The honest fix is at the *renderer* level, not the call site: a Ruby-compatible
float renderer used by `p`/`puts` **and** by container `inspect` (which means the
boxed/`SpValue` rendering path as well), i.e. a value-model piece like the
frozen flag. The call-site wrapper cannot cover nested floats and fights the
analyzer's nilable reads.
