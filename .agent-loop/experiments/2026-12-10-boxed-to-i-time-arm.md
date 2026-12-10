# 2026-12-10 — n318 slice 1: `sp_to_i_any` / `sp_to_f_any` answer a Time

**Item.** The boxed-helper arm census n317 named (the 21 wrong answers its A/B of the
opened `rescue NoMethodError` claim produced). First slice, as `## NEXT` set it: a boxed
`Time` asking `to_i` / `to_f` raises `undefined method 'to_i' for an instance of Time`
where CRuby answers the epoch seconds (and its float).

**Hypothesis (as handed off).** "`sp_to_i_any` in `src/crystal_runtime.h` has no `Time`
arm; add the overload (`t.to_unix`)."

**Disproved, and the real cause found.** The `Time` overloads already exist — they are
emitted from the prelude block in `src/codegen_crystal.c` (~73771) and are gated on
`g->uses_to_i_time` / `g->uses_to_f_time`, which are set only from `cr_expr_may_time(recv)`
at the *call site*. `cr_expr_may_time` recognises a literal `Time.at`, a Time-typed local
and a Time-result receiver; it cannot follow a block parameter bound over a mixed array
literal (`[Time.at(1), 2].each { |v| v.to_i }`), so no site sets the flag and no overload
is emitted. `SpValue::Raw` (`src/crystal_runtime.h:696`) has no `Time` member either, so a
`Time` reaches these helpers only as a *Crystal union member* — there is nothing to add to
the runtime file. **The gate, not the helper, is the fix.**

**Experiment 1 — is the missing overload the whole story?** Hand-added
`def self.sp_to_i_any(x : Time); x.to_unix; end` to the emitted `.cr` of the specimen and
built: it prints `5`, CRuby's answer (`test/boxed_to_i_nomethod.rb`: `Time.at(5).to_i`,
then `to_f` → `5.0`). Confirms the shape before touching the emitter.

**Experiment 2 — probe through the emitter.** `/tmp/opencode/n318/probe1.rb` covers the
shapes: `v.to_i` and `v.to_f` for `v` a block parameter over `[Time.at(...), ...]`, a
boxed global, a `to_i`-typed read. With a program-level gate it builds and is
**byte-identical to CRuby** (`5 / 1 / 12 / 2 / 0 / 501.0 / 3.0`).

**The change.** A `cr_program_has_time(g)` pre-scan (cached in `CrGen.has_time`, node scan
for a `TY_TIME` analyzer type) replaces the two call-site gates: if the program mentions a
`Time` at all, the program gets the `Time` overloads. That is sound because Ruby's `Time`
always answers `to_i`/`to_f`; the only program that could disagree is one that redefines
`Time#to_i`, and every such program is already refused by name ("a class named 'Time' (a
Crystal stdlib type of the same name is a generic and cannot be reopened)") — verified by
grep, so no guard is needed.

**Cost.** `cr_program_has_time` emits the two overloads for every program that mentions a
`Time`, whether or not one reaches a boxed `to_i`. Manifest delta after the change is
**exactly one row** (`test_harness_batch_2453_2456`, a BUILDFAIL program that happens to
mention a Time; re-run through the corpus harness it stays BUILDFAIL). 6,258 refused before
and after, 2,901 emitted before and after: **no program enters or leaves the emitted set**,
so no baselined PASS can move — every other emitted program's bytes are unchanged.

**Gain measurement (needs the claim open).** The specimen is REFUSED at HEAD because it
rescues `NoMethodError` (n317's parked claim), so its PASS is invisible until the claim
opens. Measured with a clause-open build (`bin/spinel.nme` = this source with
`!sp_streq(n, "NoMethodError") &&` dropped from `cr_exc_declared_class`, ~19848) over
n317's 111-program flip list (`/tmp/opencode/n317/list111.txt`):

    n317 (clause open, no Time arm):  PASS 15   DIFF 21   BUILDFAIL 75
    n318 (clause open, Time arm):     PASS 16   DIFF 20   BUILDFAIL 75

`test_boxed_to_i_nomethod` **DIFF → PASS**, byte-identical; every other verdict identical.

**Conclusion / state.** Landed: 0 verdict moves at HEAD (the credit joins the claim),
one arm closed in the census list, 111-flip measurement now 16 PASS / 20 DIFF / 75
BUILDFAIL. Re-entry for the parked claim (BLOCKERS 2026-12-09) still needs ≥20 of the 111
PASS with 0 DIFF, so four more census rungs: the `ptr_array` nil-element read/store family
(5), boxed `step` (2), `dynamic_send` (2), `sp_box_send`'s Symbol/Struct/flatten/each_line
arms (5).

**Reproduce.**

    SPINEL=$PWD/bin/spinel.nme bash scripts/crystal_corpus.sh \
        /tmp/opencode/n317/list111.txt /tmp/opencode/n318/run111 16
    ./bin/spinel --target crystal test/boxed_to_i_nomethod.rb -S   # refused at HEAD
