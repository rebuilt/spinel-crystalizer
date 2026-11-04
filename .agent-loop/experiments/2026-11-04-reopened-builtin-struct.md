# A reopened builtin struct is emitted as `struct`, not `class`

Iteration 627 (2026-11-04), M3 item: the BUILDFAIL row
`symbol_reopen_string_names` (family `yield-value`; the same seam as the
reopened-Float row).

## Hypothesis

Crystal's `Symbol` and `Float64` are structs. A Ruby reopen (`class Symbol …`,
`class Float …`) was emitted as `class <mapped name>`, so Crystal rejected it
with "Symbol is not a class, it's a struct" / "Float is not a class, it's a
struct". Reopening a struct as `struct` is valid and the user methods override
the stdlib ones.

## Commands and probes

```
bin/spinel --target crystal test/symbol_reopen_string_names.rb -S > p.cr
crystal build --release -o p.bin p.cr; ./p.bin > got.out
ruby test/symbol_reopen_string_names.rb > ref.out; diff -u ref.out got.out
```

Before: build error at `class Symbol`. After emitting `struct Symbol`, the
program is byte-identical to CRuby (the reopen's own `index`/`<`/`count`/`[]`
answer, and the untouched Symbol methods keep their String-rewrite answers).

## Change

The builtin-reopen header already special-cased `Integer` → `struct Int`; it
now also spells `Float` → `struct Float64` and `Symbol` → `struct Symbol`.

## Result

`test_symbol_reopen_string_names` is **BUILDFAIL→PASS**. Manifest delta is 2
programs (the other is `test_yield_receiver_builtin_reopened`, which still
fails one step later); the targeted 2-program run gives the target PASS and
leaves the other BUILDFAIL, **0 regressions**. Gate green (`JOBS=12`; ledger
agree=107 refuse=19 diverge=2). Expected at HEAD **PASS 1,544 / DIFF 37 /
BUILDFAIL 300**.

## Still open on the same seam

`test_yield_receiver_builtin_reopened` now builds past the Float header and
fails because its `class Integer; def abs = "int-abs"` reopen overrides
`Int#abs`, which Crystal's own `Int#>>` calls (`self >> count.abs`). Ruby's C
internals never dispatch through the Ruby method, so this needs the
reopened-builtin dispatch model (emit the user method under a helper name and
route the program's own calls to it). Measured; not part of this step.
