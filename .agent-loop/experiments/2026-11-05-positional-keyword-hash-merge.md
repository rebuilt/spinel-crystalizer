# A positional keyword-argument hash on a Hash receiver's merge (2 REFUSED→PASS, 2 exposures)

Date: 2026-11-05 (iteration 717).

## Frontier item

The refusal survey's `a keyword-argument hash in a positional position` bucket
(110 first-obstacle programs). Iteration 708's node walker had no case for
`NK_KeywordHashNode`, so `h.merge(c: 3)` — Ruby passes a `{c: 3}` Hash — was a
named refusal.

## Measured first

Emitting EVERY positional keyword hash as its Symbol-keyed Hash literal was
measured over the 47 affected programs: **1 REFUSED→PASS** and **~40
REFUSED→BUILDFAIL** exposures (each exposes its own unrelated next seam: File
options, `Process.spawn`, `String#gsub(re, hash)`, IO arguments, …). That trade
was refused, and the emission was gated.

## Implemented

`cr_emit_expr` gained an `NK_KeywordHashNode` case that emits Ruby's Hash
literal (`{ :c => 3 }`) ONLY when the enclosing call is a `merge`/`update`/
`merge!` on a HASH receiver (found through the node's ArgumentsNode parent).
Every other positional keyword hash keeps the existing named refusal.

## Result

`test_hash_dispatch_missing_cells` and `test_sym_int_hash_merge`
REFUSED→**PASS**, byte-identical to CRuby. Manifest delta: 4 programs — the two
gains plus two REFUSED→BUILDFAIL exposures
(`test_hash_merge_block_value_widens_user_merge`,
`test_polypoly_hash_assoc_to_proc`, each stopping at its own next seam). No PASS
regressions, no new DIFF.

Gate: the full `crystal_agent_gate.sh` at `JOBS=12`.
