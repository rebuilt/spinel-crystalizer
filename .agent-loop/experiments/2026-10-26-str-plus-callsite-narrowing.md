# 2026-10-26 — String `+` call site + nil-tested branch narrowing

- Date: 2026-10-26 (driver iteration 19 / loop 60)
- Item: the `String#+`-with-a-union cluster's remaining seam: the `+` call site,
  plus the nil-use narrowing it exposes on `test_concat_print_poly_unbox`.

## Changes

1. **`+` call site** (the same helper the `+=` path uses, iteration 59): a String
   receiver whose operand is not statically a String/SpStr, **or is a method
   call** (`def own; @own; end` with a nilable ivar emits `String?` although the
   analyzer types the call String), goes through `sp_str_plus`.
2. **Nil-tested branch narrowing** in `cr_scan_nil_uses`: for
   `x.nil? ? a : x` (and `if x` / `unless x.nil?` forms) a read of `x` in the
   non-nil branch cannot see nil, so it counts as a nil-safe read. The first
   version bumped the safe count for every such read and double-counted the ones
   the plain scan already marks safe (`x.to_s`, `p x`, `x || d`), making
   `safe > reads`; `cr_all_reads_nil_safe` then declared a nilable local
   concrete and `test_array_get_index_ranges` regressed PASS→DIFF (its
   `x = a[i]; x.nil? ? "nil" : x.to_s` read `a[i]` instead of `a[i]?`). The
   narrowing now skips a read whose plain-scan position is already safe.

## Result

```
test_concat_print_poly_unbox        BUILDFAIL -> PASS
test_gc_grandparent_ivar_scan       BUILDFAIL -> PASS
test_i1041                          BUILDFAIL -> PASS
```

Manifest changed for 63 programs (the `String + <call>` sites); all were re-run:
45 baselined PASSes stay PASS, the 4 baselined DIFFs stay DIFF, and the other
12 were BUILDFAIL. One regression was caught by that run
(`test_array_get_index_ranges`) and fixed by the narrowing bookkeeping above.
`test_nullable_poly_hash_arg_unbox` still fails: its receiver is an untyped
method parameter (`n + 100` inside `def act(n)` called with several types), so
the analyzer gives no String kind to key the rewrite on — a separate seam.

Expected corpus: **PASS 898, DIFF 72, BUILDFAIL 366, REFUSED 6,601**.
