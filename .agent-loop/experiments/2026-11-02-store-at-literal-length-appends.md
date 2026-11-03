# 2026-11-02 — a store at the literal length is the append Ruby performs (latent divergence closed)

Iteration 513. Frontier: the nil-extension rung's SAFE half — a store whose index
is exactly the receiver's length.

## Measurement

    b = [1]
    b[1] = 2      # Ruby: [1, 2]
    p b

The emitted `b[1_i64] = 2_i64` RAISES Crystal's IndexError: **Crystal's
`Array#[]=` does not append at index == size** (it does for an EMPTY array, which
is why `a = []; a[0] = 1` worked and hid the gap). Ruby's `[]=` grows the array,
so this was a silent divergence in every program that stores at the length.

## Change

In the index-store arm, when the receiver is a LOCAL whose single write is an
array literal, no other call mutates that local (no `<<`/`push`/`concat`/`unshift`/
`insert`/`pop`/`shift`/`clear`/`delete_at`/`[]=` and no call that hands it to a
callee), and the index is a LITERAL equal to the literal's length, the store is
emitted as `recv << value` — exactly Ruby's append. An index PAST the length still
needs Ruby's nil padding (the nil-extension rung) and keeps the existing spelling.

## Result

The three-line probe now matches CRuby byte-for-byte. The manifest check is
UNCHANGED: no corpus program currently emits this shape, so this closes a latent
divergence rather than moving a status. (The same static-length idea is what
iteration 504 could not use for the masgn INDEX targets, where the analyzer's
`[]=` siblings defeat the mutator scan; here the store is the node itself and the
scan skips it.)

Gate green (`JOBS=12`: build, refusal gate, emission manifest unchanged, DIFF
inventory, ledger agree=107 refuse=19 diverge=2).

Counts unchanged: **PASS 1,464**, DIFF **88** (2 rows owed), BUILDFAIL **320**,
REFUSED **7,285**.
