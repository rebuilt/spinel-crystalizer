# 2026-11-03 (25) — the nil-use tally needs a per-read set, not incremental patches (measured; no source change)

Follow-up to iteration 594. The walk log this time identified the duplicate
precisely, and the fix that looks right makes the tally worse.

## What the log shows

For `test_array_literal_range_past_end`, printing every child the nil-use scan
visits:

```
[DBG walk arr 163:StatementsNode -> 164:CallNode]        (the `p x.size` body)
[DBG walk ref 164:CallNode -> 165:ArgumentsNode]
[DBG walk arr 165:ArgumentsNode -> 166:CallNode]        (`x.size`)
[DBG walk ref 166:CallNode -> 167:LocalVariableReadNode]   (FIRST)
[DBG walk ref 166:CallNode -> 167:LocalVariableReadNode]   (SECOND)
```

The read `x` sits in BOTH a REF slot and an array slot of its `CallNode` parent
(`x.size`'s receiver is reachable through two child lists), so the generic walk
counts it twice, both times `safe=0`. `x` therefore reads `7 / 6` and
`cr_all_reads_nil_safe` (`reads == safe`) can never hold, so `x` stays
`Array(Int64)` and `a[4..]` keeps the raising read.

## What the obvious fix does

Marking each visited child in the per-call `handled` array (so the second slot
skips it) — a two-line change — does NOT balance the tally; it makes it WORSE:

```
before dedupe:  [DBG niluse x reads=7 safe=6]
after  dedupe:  [DBG niluse x reads=7 safe=3]
```

The two visits are not interchangeable: the narrowed-region mark
(`cr_mark_narrowed_reads`, which bumps `safe` only by design) and the generic
walk (which bumps `reads`) pair up through those visits, so removing one drops
`safe` bumps without dropping the corresponding `reads`. The `7/3` result also
means the change would make some locals CONCRETE that are nilable today — a
regression risk with no upside.

## Conclusion

The tally is a pair of counters per NAME, and reads can be visited from more than
one child slot (and marked from a second path). Incremental patching cannot keep
`reads == safe` meaningful. The next attempt should key the tally by READ NODE
(a set of ids per name, `safe` a set of ids too) and compute
`all_reads_nil_safe = every read id of the name ∈ the safe set`. That removes the
double-visit and double-mark problems at once, and makes the `if x` predicate and
a `&.` receiver easy to add correctly.

Both attempted patches are reverted; the tree is at HEAD.

Counts unchanged: PASS 1,522 expected / DIFF 52 / BUILDFAIL 307 / REFUSED 7,276.
