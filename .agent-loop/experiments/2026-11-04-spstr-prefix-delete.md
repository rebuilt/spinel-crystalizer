# SpStr prefix/suffix predicates and `delete`

Iteration 630 (2026-11-04), M3 item: the BUILDFAIL row
`frozen_nul_literal_cache` (a String read on the mutable-String handle).

## Hypothesis

The backend's mutable Ruby String is `SpStr`, whose curated read surface lacks
`start_with?`/`end_with?` and `delete`. The frozen-NUL program stores the
result of `a + "pad\0"` into an array that is typed `Array(SpStr)`, so
`s.start_with?(...)` and `res[0].delete("\0")` failed to build
("undefined method 'starts_with?' for SpStr"). Adding the reads to SpStr as a
gated reopen closes them without touching the shared runtime text.

## Commands and probes

```
bin/spinel --target crystal test/frozen_nul_literal_cache.rb -S > p.cr
crystal build --release -o p.bin p.cr
```

Before: `undefined method 'starts_with?' for SpStr`, then
`undefined method 'delete' for SpStr`. Crystal's String predicates take ONE
candidate, while Ruby accepts several, so the reopen iterates `any?`.

## Change

A gated `class SpStr` reopen (emitted when a `start_with?`/`end_with?` call is
emitted) supplies `starts_with?`/`start_with?`/`ends_with?`/`end_with?`
(any? over the candidates on `@io.to_s`) and `delete(*others)` (chained
deletes, answering a fresh String as Ruby does).

## Result

The target is byte-identical to CRuby. Manifest delta is 17 programs (every
program using `start_with?`/`end_with?` gets the small reopen); the targeted
17-program run keeps its 11 PASSes and 5 other BUILDFAILs, and moves the target
**BUILDFAIL→PASS**, **0 regressions**. Gate green (`JOBS=12`; ledger
agree=107 refuse=19 diverge=2). Expected at HEAD **PASS 1,545 / DIFF 37 /
BUILDFAIL 299**.
