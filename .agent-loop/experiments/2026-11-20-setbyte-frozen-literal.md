# 2026-11-20 — setbyte on a FROZEN literal answers Ruby's FrozenError (n16)

Item (1) of n15's frontier: `test/bundle_classd_43.rb` carries
`# frozen_string_literal: true` and asks `"abc".setbyte(0, 67)` (direct literal)
and `s = "abc"; s.setbyte(0, 67)` (local bound to one). HEAD refuses both with
`method 'setbyte' is not in the Crystal subset` (SPINEL_CRYSTAL_WHYS=1,
`/tmp/exp/setbyte-frozen/p_lit.rb`, `p_pragma_local.rb`); the no-pragma twin
(`p_nopragma.rb`) already emits `s = SpStr.wrap("abc")` + `sp_str_setbyte(s, …)`
and runs byte-identical, so only the two frozen sites are missing.

## Hypothesis

The n916/n917 frozen model already answers this shape: the generic frozen-mutator
arm (`cr_str_mut_frozen_raise` × `cr_recv_is_frozen_str_value`,
`SpFrz.raise_frz("can't modify frozen String: #{recv.inspect}")`) fires for
`concat`/`<<`/`slice!`… but NOT for `setbyte`, whose own comment says "their
index is validated before the frozen bit". If Ruby's FrozenError is reachable
with a cheap static index check, adding `setbyte` to that gate is the whole rung.

## Measurements (CRuby 4.0.9, /tmp/exp/setbyte-frozen/probe1.rb)

    frozen in-range int   FrozenError: can't modify frozen String: "abc"
    frozen out-of-range   IndexError: index 3 out of string          <- FIRST
    frozen neg in-range   FrozenError (0.9-float idx: FrozenError too)
    frozen neg out        IndexError: index -4 out of string         <- FIRST
    frozen empty idx0     IndexError: index 0 out of string          <- FIRST
    frozen bad value 300  FrozenError                                <- AFTER
    frozen sym/nil value  TypeError                                  <- AFTER
    frozen bignum idx     RangeError: bignum too big…                <- FIRST
    arity 1               ArgumentError                              <- FIRST

So Ruby's order is: index-to-integer, bounds, FROZEN, value-conversion.
The raise is claimable when the index is statically in range `[-len, len-1]`
and cannot itself raise (a plain literal IntegerNode; the bignum literal case
is the pre-existing node-table `long` exposure that iteration 917's
`cr_frozen_mut_codepoint` already accepts). The VALUE argument needs NO gate:
its conversion runs after the frozen check (300/:sym/nil all answer FrozenError).

## Discriminator: is the local frozen-provable?

`cr_str_frozen_static` follows a local whose ONLY write is a proven-frozen value
(line 40488), and a StringNode's `fzl` flag IS the file pragma (the comment at
40312: "Spinel freezes every literal as its own policy (the fzl node flag
records that, NOT the pragma)" — and `cr_node_file_freezes_lits` asks the
parser's per-file fact). Confirmed by the refusal shape: the analyzer DECLINES
its `<<`-promotion when `frozen_literal_write` (analyze.c:52275), so
`s = "abc"` under the pragma stays TY_STRING and `srt == TY_STRING` at the arm.

## Design

`cr_str_mut_frozen_raise` gains `setbyte` (argc == 2, block < 0) gated by a new
`cr_frozen_str_len(g, recv, 0)` — the receiver's STATIC byte length when it is
a file-frozen StringNode (via `nt_str_len(...,"content")`, the same decoded
bytes the emitter escapes), a parenthesised one, or a local whose only write is
one (mirroring `cr_str_frozen_static`'s route, no more) — and the literal index
sits in `[-len, len-1]`. Everything else (order of evaluation, `SpFrz.raise_frz`
message, `FrozenError < Exception` class, `e.message`) is the shipped n916/917
model; `rescue FrozenError => e` catches it because the emitted class is named
Ruby's.

## Result

Implemented as designed — and the program then STILL diverged on line 4:
`@s = "abc".dup` into a `String | SpStr` ivar slot emitted the plain Crystal
`"abc".dup()`, so `sp_str_setbyte`'s generic arm answered the VALUE and the
mutation was a silent no-op (`abc` where CRuby prints `Cbc`). The frozen rung
and this second seam landed together: `cr_str_transform_value` gained the
zero-argument `dup`/`clone` cases (with Ruby's frozen rule — `clone` of a
statically frozen String is excluded, `dup` always unfreezes), so a dup'd
String stored into the mutated `String | SpStr` slot takes the same
`SpStr.wrap(...)` the transforms already take.

`test/bundle_classd_43.rb` REFUSED→PASS, byte-identical to live CRuby and to
the corpus run's oracle, exit 0. Manifest delta EXACTLY one program
(2,308 emitted / 9,159). Targeted subset of 61 setbyte/`freeze` programs:
no other transition (5 PASS held, 56 REFUSED held). Gate green:
agree=129 refuse=16 diverge=0.
