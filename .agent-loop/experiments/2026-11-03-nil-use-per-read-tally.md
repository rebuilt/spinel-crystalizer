# 2026-11-03 (26) — the nil-use tally is re-keyed by read node, and a local declared `T?` keeps its nil-tolerant reads (1 DIFF→PASS)

## Design change (the one 596 named)

`NilUseTally` kept a pair of counters per local NAME. A read can be reachable
from more than one child slot of its parent (`x.size`'s receiver sits in a REF
slot AND an array slot), and the branch narrowing marks a read from a second
path, so the counters could never balance. The tally is now keyed by the READ
NODE:

- `NilUseRec { name, node, safe }`, one record per read (idempotent: a repeat
  visit only turns `safe` on), with `nrec` saved/restored alongside `n` around a
  method's pre-pass;
- every path that marks a read safe hands over the node id
  (`cr_nil_slot`, `cr_mark_narrowed_reads`' mark, the plain scan);
- `cr_all_reads_nil_safe` = the local has at least one record and every record is
  safe.

With that, two reads the old tally could not express became easy and correct:
an `&.` call's receiver is nil-safe (it skips the call on nil), and the
predicate of `if x` / `unless x` IS the nil test.

## The remaining piece

`test_array_literal_range_past_end` declares `x : Array(Int64)? = a[4..]?` from
the first binding, but a REBIND (`x = a[rng]`) took the raising read again: the
`missing` logic lives in the first-binding branch only. A new `miss_locals` set
records every local declared `T?` that way, and a rebind of one emits its value
with `nil_ok` set.

## Result

`test_array_literal_range_past_end` is byte-identical to CRuby. Manifest delta is
11 programs; all re-run through the corpus harness: 9 PASS stay PASS, 2 DIFF stay
DIFF, and the target goes **DIFF→PASS** — 0 regressions.

Counts at HEAD: PASS **1,523** expected, DIFF 51, BUILDFAIL 307. Owed at the next
adoption: REMOVE `test_dir_glob_slash_and_dedup` (595) and
`test_array_literal_range_past_end`.
