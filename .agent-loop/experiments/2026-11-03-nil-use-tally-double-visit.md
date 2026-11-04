# 2026-11-03 (23) — the nil-use tally counts a guarded read TWICE (measured; no source change)

## Where the rung already is

The emitter already has the machinery for "a local whose reads are nil-tested
takes its writes nil-tolerantly": the statement-write arm declares `T?` and sets
`nil_ok` when

```
missing = cr_maybe_missing(g, val) && cr_all_reads_nil_safe(&g->nil_uses, name)
```

and `cr_maybe_missing` already covers an ARRAY `[]` read (and `gets`).
`cr_all_reads_nil_safe` is `reads > 0 && reads == safe`.

## The measurement

`test_array_literal_range_past_end`'s `x = a[4..]` should therefore become
`x : Array(Int64)? = a[4..]?`. Instrumenting the tally printed

```
[DBG niluse x reads=7 safe=6 mm=1]
```

— one read short. Printing each visit of a read of `x` showed the same NODE id
visited twice, both times with `safe=0`:

```
[DBG read x id=167 safe=0 parent=CallNode name=size]      (twice)
```

That read is the `x` in `p x.size if x`. `cr_mark_narrowed_reads` (the
`if x` / `x.nil?` narrowing) deliberately bumps only `safe` for reads the plain
scan did not already mark, relying on the GENERIC child walk to count the same
read once as `reads` — the comment in that function says as much ("bumping those
again would make safe exceed reads"). Here the generic walk visits the modifier
`if`'s statements subtree twice (the node table carries the same child in more
than one place), so the read is counted twice as unsafe and the mark can never
balance it. Confirmed independently: without `p x.size if x` the local IS
declared `Array(Int64)?` with `a[4..]?` and the first lines match.

Three smaller, individually-correct additions were tried and dropped with it: an
`&.` receiver counts as a nil-safe read; the `if x` predicate itself is a nil
test; and the generic child walk dedupes a child that appears in more than one
slot of a node. None of them moved the tally (`x` still reads 7/safe 6), so the
double visit is NOT a duplicate child slot: it comes from the narrowed region
being walked twice (the mark bumps only `safe`, and something else re-walks the
same subtree as unsafe). That is where the next attempt starts.

## Next attempt

Dedupe the generic child walk by node id (a visited set) or make
`cr_mark_narrowed_reads` bump `reads` and `safe` together and mark the narrowed
body handled; then re-run the nil-local programs (`test_array_literal_range_past_end`,
`test_or_default_never_nil`, `test_hash_nil_key_program_last_print`,
`test_hoisted_arg_keeps_nil`) and require 0 PASS regressions — the 592 attempt
regressed six programs when the READ became nilable without a nil-tolerant use,
so the tally must stay conservative.

Counts unchanged: PASS 1,521 expected / DIFF 53 / BUILDFAIL 307 / REFUSED 7,276.
