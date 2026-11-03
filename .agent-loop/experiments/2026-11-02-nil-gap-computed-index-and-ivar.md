# 2026-11-02 — the nil-gap widening: computed indices, `<<` chains and ivars (1 DIFF→PASS)

Iteration 528. Frontier: the M2 `fixable` row
`test_array_pad_through_sequence_receiver` (iteration 527 closed only its
literal-index half). The test is a single program whose eleven stores each hit a
different shape, so the row is really five seams.

## Measurement

    bin/spinel --target crystal test/array_pad_through_sequence_receiver.rb -S
    crystal build --release -o p.bin p.cr && ./p.bin    # Ruby: ref.out

Before this change the emitted program raised `IndexError` in its FIRST store,
`(lg(:a1); a)[i] = 7`, with `a` still `Array(Int64)` — the scan accepted only an
`IntegerNode` index, and `i = 4 + ARGV.size` is a call. Instrumenting the scan
(`[gap] <name> lit conc writes gap ok`) showed the other four shapes each failing
one gate:

| shape | gate that failed |
|---|---|
| `(lg(:a1); a)[i] = 7` (computed index) | index not `IntegerNode` |
| `((lg(:b1); lg(:b2); b))[j] = 2.5` | computed index; then the read walk |
| `(c)[3 + ARGV.size] = 5` | `(c)`'s body is the EXPRESSION, not a StatementsNode |
| `((lg(:e1); e) << 2)[i] = 6` | the receiver is a `<<` call over a sequence |
| `(lg(:h1); @a)[i] = v` | ivars had no gap model at all |

A `[chain]` dump of each rejected read showed the last two shapes' blocker was
not shape but LIVENESS: the analyzer rewrites a parenthesised store receiver to
its inner expression and leaves `ParenthesesNode → StatementsNode → read` in the
node table unreferenced (`par[paren] == -1`). The whole-table name scan still
found that read and its nil-tolerance could not be proved.

## Change

1. `cr_scan_gap_arrays`: an index the analyzer types `TY_INT` counts as a hole
   (a computed index may pass the end; an in-range store is neutral).
2. `cr_seq_local_read_d` climbs `<<`/`push` (both answer their receiver) on top
   of the parentheses; `cr_store_seq_value` is the read-side twin, and
   `cr_body_value` reads either body shape (last statement, or the lone
   expression Prism leaves unwrapped).
3. `cr_node_live` skips reads left behind by a desugar in both read walks.
4. `cr_scan_gap_ivars` + `cr_ivar_gap_pinned`: the ivar half — one literal write
   in `initialize`, top-level-owned slot, every read nil-tolerant, then the
   declaration spells `Array(T?)` and the literal spells `[...] of T?`.
   `cr_recv_gap_array` answers for an ivar receiver and `sp_arr_gap_store`
   gains an `Int32` index overload.
5. `cr_gap_read_ok`: the value of a method body is Ruby's implicit return, so it
   is nil-tolerant for the same reason an explicit `return a` already was.

## Result

The program now prints CRuby's eleven lines exactly (`diff` clean). The emission
manifest moves exactly 10 programs: the canary (DIFF→PASS) plus nine that only
change shape because the widened spellings reach them. Their verdicts were
re-measured with `crystal_corpus.sh` on that 10-program subset: **7 PASS / 3
BUILDFAIL**, and the three were BUILDFAIL at the baseline too — no PASS
regression, no new DIFF.

The ivar gate is deliberately narrow: a SECOND write to the ivar keeps today's
spelling (`Array(Int64)` handed to the widened slot would not compile), and so do
an inherited slot, a Struct/Data member, an SpStr array and an empty-literal pin.
The residual (a caller that consumes a widened method's answer concretely) is the
same escape the local model already allows for an explicit `return`.

Gate green (`JOBS=12`). Counts at HEAD: **PASS 1,472 / DIFF 85 (0 fixable) /
BUILDFAIL 317 / REFUSED 7,283**. The inventory row for the canary is stale from
now until the next adoption.
