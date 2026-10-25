# 2026-10-25 — `exception_backtrace_empty` is oracle/environmental

- Date: 2026-10-25 (iteration 25)
- Corpus key: `test_exception_backtrace_empty` (exception-render / fixable)
- Hypothesis: the backend could render Ruby's backtrace shape.
- Cheapest discriminating test: emit/build/diff the target and compare the live
  CRuby oracle with the test's `.expected`.

## Evidence

```
.expected (C backend's documented rendering):
  ArgumentError / bad arg / [] / true

live CRuby 4.0.6 (the Crystal corpus oracle):
  ArgumentError / bad arg
  ["test/exception_backtrace_empty.rb:6:in '<main>'"]
  false

Crystal backend:
  ArgumentError / bad arg
  ["t.cr:1672:1 in 'main'", ".../main.cr:10:3 in 'main'", "libc...", "..."]
  false
```

The C backend deliberately answers `[]` (no per-exception frames). The Crystal
corpus compares against **live Ruby**, whose `backtrace` is a real frame list
with source paths, line numbers and method labels. The Crystal backend prints
its own compiled-program frames — also honest, but not Ruby's.

To PASS, the backend would have to synthesize Ruby's exact strings
(`test/<file>.rb:<line>:in '<main>'` here, and Ruby's method/block frame formats
in general), i.e. implement per-exception frame tracking with Ruby's formatting.
A one-frame synthesized string for this program would pass the test without
representing the feature — dishonest.

## Conclusion: reclassify environmental

The row is `exception-render / environmental`: the mismatch is the oracle
(live Ruby's real frames vs the C backend's documented `[]`), and frame
tracking is engine behavior, not an emitter wording fix. `BLOCKERS.md` records
the frame-tracking alternative. No source changed.

This is the same class as `test_string_multiply_overflow` (live-Ruby
NoMemoryError oracle drift), reclassified in iteration 10.
