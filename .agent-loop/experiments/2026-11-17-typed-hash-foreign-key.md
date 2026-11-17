# A typed Hash read whose key cannot be its own key kind

Date: 2026-11-17 (driver iteration 2 of this run; item (n2) of the handoff)

## Question

`test/hash_poly_key_tag_check` (a DIFF iteration 4's container freeze exposed)
reads a `Hash(String, String)` with the integer `2`:

    def fetch_it(v) = NAMED[v]        # NAMED = { 'red' => '#FF0000' }.freeze
    p fetch_it(2)

Ruby's `Hash#[]` answers nil for a miss of ANY key, while the emitted typed
Crystal `Hash(String, String)[2]` raises `KeyError`. Can the read be answered
nil exactly where the miss IS the answer?

## Measurement

`/tmp/exp/hashkey`:

    ruby prog.rb                 # nil
    ./prog.bin                   # Unhandled exception: Missing hash key: 2

Probe of the nil-answering form (`/tmp/exp/hashkey/p1.cr`):

    h = {"red" => "#FF0000"}
    h["red"]?   # "#FF0000"
    h[2]?       # nil
    h[2.5]?     # nil
    h[:red]?    # nil
    {7 => "s"}[7.0]?   # "s"   (Crystal coerces Int==Float here; Ruby answers nil,
                               #  so the arm must stay off that shape)

Conclusion: `[]?` is Ruby's miss rule for a foreign key kind, but it makes the
read's type `T?`, so the arm is claimed only where the miss is the whole answer.

## Implementation

`cr_emit_index_call`'s nilable decision gains one arm: a one-argument read on a
Hash receiver, key not a Range, `cr_hash_key_needs_any` proving the key's static
kind cannot be the receiver's own key kind (a poly key may equal it at run time
and keeps its own path), and not a default-proc hash (whose block answers a
miss).

## Result

Manifest delta is EXACTLY two programs:

    test_hash_poly_key_tag_check    DIFF   -> PASS   (the target)
    test_ivar_recv_before_call_arg  PASS   -> PASS   (re-emitted, held)

Both were run through `scripts/crystal_corpus.sh` (`/tmp/sub2`): PASS, PASS.
0 regressions, no new DIFF; the owed inventory row for the target is no longer
needed because the program is no longer a DIFF. Full
`scripts/crystal_agent_gate.sh` is green.

## Side finding (recorded, not acted on)

The `Math.lgamma` claim in this tree's in-flight STATE draft was wrong: `ruby
4.0.9` (revision 3e93b23afc) answers sign -1 at every negative integer pole
(`-1.0/-2.0/-3.0/-4.0/-0.0`) and +1 at `0.0`, which the emitted
`sp_lgamma_sign` already reproduces; `test/issue_3016` and `test/issue_3116`
both PASS at this HEAD. Iteration 886's polarity stands.
