# `[].transpose` on a boxed empty literal

Iteration 639 (2026-11-04), M3 item: the BUILDFAIL row `issue_3223`
(`[].transpose` beside empty `fill`/`rotate`/`product` calls).

## Hypothesis

Crystal's `Array#transpose` derives its element type with
`Enumerable.element_type`, which calls `each` on an element. The emitter boxes
an empty literal (`[]`) as `Array(SpValue).new` in this call context, so
`transpose` runs that macro on an `SpValue` and fails to compile. Ruby's
`[].transpose` is simply `[]`.

## Commands and probes

```
bin/spinel --target crystal test/issue_3223.rb -S > p.cr
crystal build --release -o p.bin p.cr
```

Isolating the six calls showed only the `[].transpose` line failing; the other
empty-boxed calls (`fill`, `rotate`, `product`, `zip`) build.

## Change

A `transpose` call whose receiver is a provably EMPTY array literal emits
`([] of Int64)` — Ruby's empty answer, with no element type for the library
macro to inspect.

## Result

The target is byte-identical to CRuby. Manifest delta is exactly that program
(HASH-only); the one-program corpus run is PASS (was BUILDFAIL), **0
regressions**. Gate green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2).
Expected at HEAD **PASS 1,550 / DIFF 37 / BUILDFAIL 294**.
