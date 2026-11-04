# `$poly_global || fallback` tested Crystal truthiness

Iteration 620 (2026-11-04), M3 item: the DIFF row
`test_parentheses_hash_fallback` (family `poly-container`).

## Hypothesis

The program's `$c = nil; h = $c || (puts :fb; {})` must evaluate the fallback,
because Ruby's nil is falsy. A POLY global's `SpGlob` slot is a boxed
`SpValue`, and a boxed nil is a truthy OBJECT in Crystal, so the emitted
`SpGlob.c || ...` answered the boxed nil. The next `h[:k] = 1` then went
through `sp_hash_store_any`'s generic arm and called `[]=` on the SpValue,
which raised `undefined method '[]='`. (The local twin, `c = nil`, already
worked: Crystal's own nil is falsy.)

## Commands and probes

```
bin/spinel --target crystal test/parentheses_hash_fallback.rb -S > p.cr
crystal build --release -o p.bin p.cr; ./p.bin > got.out
ruby test/parentheses_hash_fallback.rb > ref.out; diff -u ref.out got.out
```

Before: `h = (SpGlob.c || (puts(:fb)\nHash(...).new))`, then a run-time
ArgumentError from `sp_hash_store_any`. `cr_or_needs_truthy` only asked
`cr_node_is_spvalue`, which covers boxed locals/ivars but not a POLY global.

## Change

`cr_or_needs_truthy` now also answers true for `cr_recv_boxed_global` (a global
whose `SpGlob` slot is the boxed `SpValue`), so the `||` emits the runtime's
`sp_or(SpGlob.c) do ... end`, which implements Ruby's nil/false test. One
forward declaration was added for the helper.

## Result

The target is byte-identical to CRuby. Manifest delta is exactly that program
(HASH-only); the one-program corpus run is PASS (was DIFF), **0 regressions**.
Gate green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2). Expected at HEAD
**PASS 1,536 / DIFF 40 / BUILDFAIL 305**; the inventory row stays until the
next full-run adoption removes it.
