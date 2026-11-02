# 2026-11-02 — index-target masgn with a static-length simulation: measured and REVERTED

Iteration 504. Second attempt at the INDEX-target multiple assignment, this time
with the length simulated statically so that no nil padding is needed:

    r = [+"q"]                 # length 1 (the local's only write is a literal)
    r[0], r[1] = +"ab", +"cd"  # 0 < 1 -> replace, 1 == 1 -> append

The arm emitted one temp per RHS value and then, per target, `a[i] = v` for
`i < len` or `a << v` for `i == len`, refusing anything past the simulated length
(that would need Ruby's nil padding — the parked nil-extension rung).

## Why it was reverted

The arm never fired: the mutator scan that protects the simulation found `[]=`
CALL nodes on the receiver in the same scope — the analyzer/desugarer lowers the
masgn's own index stores into `[]=` calls beside the MultiWriteNode. Skipping
those by "is the call a descendant of this node" did not help, so they are
siblings of the MultiWriteNode rather than children. The whole shape therefore
needs the lowering understood first: either the desugared `[]=` calls are the
real emission point (and the MultiWriteNode is a leftover to ignore), or the
simulation has to account for them explicitly. Emitting both would double-assign.

Reverted; the tree is at HEAD (no source change) and the three `require`/`load`
word tests keep their named refusal.

## Result

No status change. Counts unchanged: **PASS 1,449**, DIFF **90**, BUILDFAIL
**316**, REFUSED **7,302**.
