# `Enumerator#peek` and the StopIteration name (implemented, measured, REVERTED)

Date: 2026-11-05 (iteration 683) — no source change.

## Finding

`test_issue_3229` (BUILDFAIL) uses three iterator operations: `next`, `peek` and
`rewind`, and finally reports the exhausted iterator's exception class
(`p (g.next rescue $!.class)` → `StopIteration`).

* `peek` has no Crystal spelling, but an iterator's state lives in its STRUCT, so
  `next` on a by-value copy answers the next element without consuming the
  receiver. A gated helper `def sp_enum_peek(it); it.next; end` plus a
  `TY_ENUMERATOR` receiver arm did emit and run correctly.
* `$!.class` on the exhausted iterator rendered `"Enumerator"` because
  `sp_ruby_class_name` maps every `…Iterator…` name to Enumerator; Crystal raises
  `Iterator::Stop`, so a `"StopIteration"` special case was added.

## Why it did not land

Two independent problems:

1. `sp_ruby_class_name` lives in the UNCONDITIONAL prelude, so the one-line
   `StopIteration` mapping changed **every emitted program's hash** (1,892 rows) —
   the manifest delta is the whole corpus and cannot be reviewed or subset-run.
   It would have to be gated behind a new `uses_…` flag, set only where an
   iterator exhaustion is observed.
2. `e.rewind` is the NEXT seam after `peek` (`undefined method 'rewind' for
   Range::ItemIterator`): rewinding a Crystal iterator needs the source
   re-evaluated, i.e. the re-iterable enumerator VALUE (frontier item 1's
   neighbour), not a method alias.

With only `peek` + a gated name mapping the program still cannot pass (rewind is
next), so both edits were reverted; the tree is at HEAD.

## State

Tree at HEAD (`5150e42e6`), gate green (manifest PASS, inventory PASS at 32
rows). Counts unchanged: **PASS 1,586 / DIFF 32 / BUILDFAIL 272 / REFUSED
7,267**.
