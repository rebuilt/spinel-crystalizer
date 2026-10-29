# 2026-10-29 — `!~` is Crystal's own ( +3 PASS); byteslice measured and dropped

## Landed: `!~` was a stale allowlist gap, not a semantic gap

Crystal 1.21 already has `String#!~`/`Regexp#!~` **and** `Object#!~` (which
answers `!(self =~ other)`, so a program's own `=~` is honoured), with Ruby's
exact `Bool` answer and no operator-precedence surprises when called as
`recv.!~(arg)`. The emitter had `=~` in `cr_builtin_ok` but not `!~`, so the
three sole-obstacle programs were refused by name. One allowlist entry:

```
"lines", "each_char", "zero?", "===", "collect", "collect!", "!~",
```

Measured over all 22 corpus programs mentioning `!~`: **+3 PASS**
(`test_issue_3019` — a user class defining `=~`; `test_not_match_op`;
`test_poly_default_reads_param`), 0 DIFF, 0 BUILDFAIL, and the 2 baselined-PASS
programs that mention `!~` still pass. Manifest: exactly those three NEW-EMIT.

## Measured and dropped: `String#byteslice`

The histogram also showed `byteslice` (3 sole programs). Crystal's
`byte_slice?` matches Ruby's `byteslice` on a probe matrix — negative start,
out-of-range start → nil, range form (including `..4`, `3..1` → `""`,
`0..-6` → `""`), three-dot ranges — except a negative COUNT, where Crystal
raises `ArgumentError("Negative count")` and Ruby answers nil. A helper
(`return nil if count < 0; s.byte_slice?(start, count)`) plus an arm for the
`(start, count)` and `(range)` forms was implemented and measured:

- `test_string_byteslice` and `test_poly_byteslice_range` still refuse: both use
  the **one-argument** `byteslice(i)` form ("substring from i"), which the arm
  did not cover.
- `test_slice_length_overflow` turned REFUSED→**DIFF**: the program reads
  `n = ARGV[0].to_i` and the corpus supplies no arguments, so Ruby sees nil and
  answers 0, while the emitted `ARGV[0_i64]` is an *unchecked* dynamic index and
  raises `IndexError` (the open "unbounded dynamic index into an array" question
  in STATE). That crash is unrelated to byteslice, but supporting byteslice is
  what lets the program reach it — a hidden divergence, which the contract
  forbids.

So the byteslice arm and its helper were reverted. What a future rung needs:
the 1-arg form, and either the dynamic-index nil answer or a reason to keep the
runtime count refused. The same `ARGV[i]` gap will bite any rung that unblocks
`test_slice_length_overflow`; it is worth its own item.

Gate green (build, refusal, manifest, inventory, ledger). Expected
adopted-relative: **PASS 1,062**, DIFF 71, BUILDFAIL 319, REFUSED 6,489.
