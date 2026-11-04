# Equality must not assert a nil operand

Iteration 621 (2026-11-04), M3 item: the DIFF row
`test_str_index_cmp_multibyte` (family `time-env`), the last unreached seam of
the string-index worksheet.

## Hypothesis

Ruby never raises on `nil == x` (it answers false) or `nil != x` (true). The
emitter already treats equality as nil-tolerant (`cmp_nil`), but it only
avoided the `.not_nil!` on a LOCAL/ivar operand; a nested read like `s[i]`
is emitted by the `[]` arm, which decides `[]?` vs `[]` from `g->nil_ok`. The
equality arm never set that flag, so `"abc"[5] == "b"` emitted
`sp_str_at_exact(...).not_nil!` and raised NilAssertionError where CRuby prints
false.

## Commands and probes

```
bin/spinel --target crystal test/str_index_cmp_multibyte.rb -S > p.cr
crystal build --release -o p.bin p.cr; ./p.bin > got.out
ruby test/str_index_cmp_multibyte.rb > ref.out; diff -u ref.out got.out
```

Lines 1–13 already agreed; line 14 (`"abc"[5] == "b"`) crashed on
`.not_nil!`. The same read is `nil == "b"` in CRuby, which is false, and line
15 (`!=`) is true.

## Change

The `cmp_nil` branches emit their operands with `g->nil_ok = 1`, so a nested
maybe-missing read takes its nilable spelling for both `==` and `!=` (and
`===`/`<=>` nil tests). Ordering comparisons keep the asserting operand.

## Result

The target is byte-identical to CRuby. Manifest delta is 10 programs; the
targeted 10-program run keeps its 8 PASSes, the target goes **DIFF→PASS**, and
`test_time_in_container` stays BUILDFAIL, **0 regressions**. Gate green
(`JOBS=12`; ledger agree=107 refuse=19 diverge=2). Expected at HEAD **PASS
1,537 / DIFF 39 / BUILDFAIL 305**; the inventory row stays until the next
full-run adoption removes it.
