# A safe-navigated blockless filter is an Enumerator over its receiver

Iteration 619 (2026-11-04), M3 item: the DIFF row
`test_safe_nav_blockless_enumerator` (family `blockless-enumerator-value`).

## Hypothesis

Ruby's blockless `select`/`reject`/`find_all`/`filter_map` answers an
Enumerator over the receiver's OWN elements (nothing is filtered without a
block). Crystal's `Hash#select()` with no block answers an EMPTY Hash
(probed: `{"a"=>1,"b"=>2}.select()` is `{}`), and its Array form wants a
block. The safe-navigation arm emitted `v.try { |t| t.select() }`, so the
hash branch answered a Hash of size 0 instead of an Enumerator of size 2.

## Commands and probes

```
bin/spinel --target crystal test/safe_nav_blockless_enumerator.rb -S > p.cr
crystal build --release -o p.bin p.cr; ./p.bin > got.out
ruby test/safe_nav_blockless_enumerator.rb > ref.out; diff -u ref.out got.out
```

Before the change the loop died on `s.class` (a `.not_nil!` asserted the nil
branch) and the non-nil branch printed `Hash` / `0`. Two separate pieces:

1. `x.class` on a nilable receiver asserted nil, but Ruby's `nil.class` is
   NilClass. The class-render arm now emits its receiver with `nil_ok = 1`.
2. The safe-nav arm now routes a blockless `select`/`reject`/`find_all`/
   `filter_map` through a gated `sp_enum_self`, which wraps the receiver's own
   elements in the runtime's `Enumerator` class (`Array(T)` as-is; `Hash(K,V)`
   as `[k, v]` pair Arrays).

## Result

The target is byte-identical to CRuby. Manifest delta is 7 programs; the
targeted 7-program corpus run gives the target **DIFF→PASS**, the three
baselined PASSes still PASS, and the three BUILDFAILs stay BUILDFAIL, **0
regressions**. Gate green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2).
Expected at HEAD **PASS 1,535 / DIFF 41 / BUILDFAIL 305**; the inventory row
stays until the next full-run adoption removes it.
