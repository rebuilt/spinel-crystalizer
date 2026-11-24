# 2026-11-24 — the `<<` bucket's call-receiver slice: a chained append on a reader call

Item: `STATE.md` `## NEXT`, "the call-receiver slice of the `<<` bucket" — the 9
sole-obstacle programs whose append receiver is a CALL that answers Ruby's
mutable String.

## Census at this HEAD

All nine named programs refuse with one and only one reason, `method '<<' is not
available on this receiver` (`test/string_append_call_receiver_order` 1 site,
`test/yield_string_param_block_append` 5, `test/string_yield_poly_param_global`
1, `test/yield_cond_handle` 5, `test/string_lent_global_rebound_block` 1,
`test/scan_param_subject_alias_grown` 1, `test/scan_subject_yield_in_block` 1,
`test/string_reader_store_routes_unaffected` 3, `test/str_method_nil_arg_no_segv`
1).  Splitting them by SHAPE, not by name:

* (A) a chained append whose inner receiver is a reader call —
  `pick(b).buf << arg("e") << arg("f")` (1 program);
* (B) a method that YIELDS a handle its block appends to — 6 programs;
* (C) a boxed/poly parameter (`test/string_yield_poly_param_global`, the parked
  boxed-container model) and a deliberate aliasing hazard
  (`test/string_lent_global_rebound_block`) — 2 programs, not this rung.

## Shape (A): the discriminating probe

Split `test/string_append_call_receiver_order.rb` into eight one-statement
programs (`/tmp/opencode/exp/n72/t1..t8.rb`).  Seven emit and build; only the
CHAIN (`t4`: `pick(b).buf << arg("e") << arg("f")`) is refused.  So the emitter
already answers `pick(b).buf << "x"` — through the may-SpStr mutator arm
(`cr_call_returns_spstr_ivar` finds `attr_reader :buf` over a slot every marking
source pins to the handle) — and the missing fact is in the CHAIN predicate:
`cr_str_append_chain_recv_d` (src/codegen_crystal.c:6112) asked only
`cr_spstr_mutator_recv(inner)` / `cr_read_may_spstr(inner)` /
`cr_value_may_spstr(inner)`, none of which is the CALL question.

Hand-patch (`t4p.cr`, built and byte-equal to CRuby, `seef`):

    sp_mut_shovel(sp_nil_recv(sp_mut_shovel(sp_nil_recv(pick(b), "buf").buf(),
                                            arg("e")), "<<"), arg("f"))

i.e. the chain arm's existing spelling, with the inner receiver emitted once.

Fix landed: factor the mutator arm's three call questions into
`cr_call_may_spstr_value` (the arm at ~38071 already asked exactly those three)
and ask the same question in the chain predicate — one place per decision, no
new recursion (iteration 654's depth hazard does not apply: the helper takes no
depth because none of its three parts recurses).

## The divergence that fix EXPOSED (measured, then closed)

With the chain claimed, the target emitted, built, and printed everything right
EXCEPT the two `FrozenError` lines:

    recv / arg x / arg y / (no FrozenError) / recv / arg z / (no FrozenError)

Both go through the may-SpStr dispatch helpers, whose non-`SpStr` arm answers
`nil` and changes nothing — while CRuby raises
`FrozenError: can't modify frozen String: "frozen"`.  That is a latent hidden
divergence in `sp_mut_shovel` / `sp_mut_concat` / `sp_concat_n` that the chain
claim merely brought into the open; landing the claim alone would have turned a
REFUSED program into a DIFF, so the frozen answer landed with it.

The model already has the fact: `SpFrz` (iteration 916/918) registers the
object identity a `freeze` call names, `SpFrz.check` raises Ruby's exact text,
and `sp_str_shovel_frz` is the gated twin `sp_str_shovel` gives way to when the
program can freeze.  What was missing was the same twin for the DISPATCH
helpers.  Landed, inside the existing `has_freeze_call` block next to
`sp_str_shovel_frz`:

    def sp_mut_shovel_frz(s : SpStr, x) : SpStr; s << x; end
    def sp_mut_shovel_frz(x, y) : SpStr?
      return x << y if x.is_a?(SpStr)
      SpFrz.check(x) if x.is_a?(String)
      nil
    end

plus `sp_mut_concat_frz` and `sp_concat_n_frz` with the same two lines.  Three
gates matter: `x.is_a?(String)` (an immediate, a user object or a container keeps
today's answer — a frozen NON-String must not inherit a String's message), the
`has_freeze_call` gate (every other program keeps the plain helper and its
hash), and `SpFrz.check` rather than `raise_frz` (`check` exists in both
`SpFrz` spellings, including the program-that-defines-FrozenError branch, and
its message is `can't modify frozen String: "frozen"` — Ruby's).

## Shape (B): proven reachable, NOT landed

Hand-patch (`y2p.cr`, built and byte-equal to CRuby): the callee's parameter and
the block type both need the union, and the block body's append becomes the
String/SpStr dispatch —

    def fill(b : String | SpStr, &block : String | SpStr ->)
      yield(b)
      b
    end
    fill(buf) do |s|
      sp_str_shovel(s, "z")
      ...

Measured trap while probing it: `def fill(b : String | SpStr, &block)` + `yield`
is `wrong number of block parameters (given 1, expected 0)` — Crystal types an
unannotated `&block` as `Proc(Nil)`, so the BLOCK annotation is not optional.
The missing emitter fact is "the first required block parameter of a method whose
body YIELDS a value `cr_scan_is_spstr` calls a mutable String IS that String",
one scope over `cr_local_glob_spstr_bind`'s single-write question; the two
programs whose parameter is POLY stay behind the parked boxed-container model.

## Residual (measured, not this rung)

The frozen check lives on the CRYSTAL-String side of the dispatch: an
`SpStr`-carried value answers the `SpStr` overload of both the plain and the
`_frz` helper and appends without consulting `SpFrz`, so
`s = +"a"; s.freeze; s << "b"` still appends where Ruby raises. That is
`sp_str_shovel_frz(s : SpStr, x)`'s pre-existing shape (iteration 918 checked the
frozen bit at the OBJECT write sites and in `frozen?`, not in the handle's
mutators); closing it means the handle's mutators asking `SpFrz.frozen?(self)`,
which every baselined `freeze`-then-mutate program then has to agree with.

## Result

Target `test/string_append_call_receiver_order` REFUSED→PASS, byte-identical to
CRuby (`seef`, two `FrozenError`s, `"snew"`, `"t"`, `"Hyq"`).  Manifest delta 69
programs: that one newly emitted, 66 baselined PASSes and 2 BUILDFAILs re-emitted
(the `freeze`-capable programs' helper block plus the `_frz` call spellings).
All 69 re-ran through the corpus harness (`-j8`, run dir
`/tmp/opencode/exp/n72/sub3`): **67 PASS / 2 BUILDFAIL**, the target the only
status transition and no baselined PASS lost. `crystal_agent_gate.sh` green
(including the difference ledger), `crystal_status.sh --check` green.
