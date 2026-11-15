# 2026-11-15 — the three seams between `shift_slice_values_at_recv_root` and PASS

Item from `STATE.md`'s `## NEXT`: land, as ONE rung, the three seams the
previous iteration's hand-patch sequence named, and lift the
multi-argument `String#prepend` refusal in the same commit
(`experiments/2026-11-15-hash-values-at-on-boxed-hash.md` seam list).

## Method

Emit the program at HEAD with the previous refusal temporarily disabled
(`/tmp/nix-shell.arlqqm/opencode/exp/rung12/`), hand-patch one seam at a time,
`crystal build --release`, diff against live CRuby 4.0.9 — then implement the
piece and re-measure the whole-program manifest.

Piece-by-piece the prediction held: after the `SpStr` method tail the program
built and printed CRuby's answer for every line but the prepend and the shift;
after the prepend fold, only the shift; after the shift helper, **zero diff**.

## What landed

1. **A `dup` method TAIL answers the mutable buffer.** `def title =
   "abcdefghij".dup` emitted a plain Crystal `String`, while the mutator CALLS on
   its answer were already spelled `sp_mut_insert(title(), …)` /
   `sp_str_slice_bang_i(title(), …)`: `cr_scan_is_spstr` reads a `dup` tail as the
   buffer, registers the scope in `spstr_returns`, and `cr_value_is_spstr`
   consults that set for a bare call — so the CALL SITE and the BODY disagreed.
   The emitter now spells the tail `SpStr.new(<recv>)` when the node is the tail
   of a def whose scope is in `spstr_returns` (`cr_tail_dup_is_registered_spstr`).
   The gate is a caller mutation (`cr_method_answer_mutated`: a String mutator
   whose receiver is a zero-argument call to the method) so a method nobody
   mutates keeps Crystal's plain `dup` — `SpStr` lacks part of the read surface
   (`upcase` on the answer of such a method is a build error), so the gate is not
   cosmetic. The mutator-name list was factored out of `cr_local_mutated_string`
   into `cr_name_is_str_mutator`, which is what both walks consult.
2. **Multi-argument `String#prepend`** — refusal REMOVED and folded. CRuby
   measured: `s = "ab"; s.prepend(s, "c")` answers `"abcab"`, so every argument is
   READ before the receiver mutates (an aliasing argument contributes its OLD
   contents, as `sp_concat_n` needed too) and they land in the order given. The
   one-value in-place mutator therefore runs BACKWARDS: `sp_mut_prepend_n(s,
   *args)` snapshots `args.map { |x| x.to_s }`, prepends `d.reverse`, answers `s`.
   Three arms (SpStr, `String | SpStr`, raising generic) mirror `sp_mut_prepend`,
   and the call-site guard stays `!cr_any_method_named(g, name)` because
   `cr_user_method_ok` does not see `class String; def prepend(a, b)` — the
   baselined PASS `test_share_strings_prepend_override` depends on that.
3. **`Array#shift(n)` / `#pop(n)` on a count.** Probed: Crystal answers
   ArgumentError `Can't shift negative count` / `Can't pop negative count`; Ruby
   answers `negative array size` for BOTH names (already spelled by `sp_arr_new`),
   and the two agree everywhere else — `shift(0)`/`pop(0)` are `[]`, a count past
   the end answers the whole array, and the returned elements match. So both go
   through a gated `sp_arr_shift_n`/`sp_arr_pop_n` that raises Ruby's text and
   otherwise answers Crystal's own. Both operands are arguments, so the receiver
   and the count are evaluated before the check as Ruby evaluates them.
   Gated to an array receiver kind with an INTEGER count and no program method of
   the name (a `to_int` count keeps the existing path).

## Blast radius (measured, all three pieces at once)

Full manifest regeneration: **exactly TWO rows move out of 9,159** (2,131 → 2,132
emitted, 7,028 → 7,027 refused):

- `test_shift_slice_values_at_recv_root`: `-` → hash, and it **BUILDS AND PRINTS
  CRUBY'S ANSWER BYTE-IDENTICALLY** (the rung's PASS).
- `test_array_new_bare_receiver`: re-emitted by the shift/pop helper, and the
  corpus harness re-ran it: **holds PASS**.

A 2-program run through `scripts/crystal_corpus.sh` reports `PASS 2` with the
target the only status change (REFUSED→PASS). Nothing else can move: every other
program's emitted bytes are identical.

Checked the neighbours the handoff warned about, all unchanged in the manifest:
the four multi-argument-`prepend` programs (`mutator_value_forms_bang_nil`,
`string_append_chain_prepend`, `string_mutator_receiver_once`,
`string_plain_mutator_result_kept`) are still refused at an EARLIER obstacle, so
the fold exposed nothing, and `test_share_strings_prepend_override`'s hash is
untouched — its own `class String#prepend(a, b)` still wins.

## Ledger

`PASS 1,989 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 109 / REFUSED 7,027` expected at
the next driver run (+1 PASS, −1 REFUSED; nothing else moved).

## Next-seam notes worth keeping

- `SpStr.new(...)` as a method's answer changes what its OTHER callers can do:
  the buffer's read surface is curated, so an unmutating caller that calls
  `m.upcase` becomes a build error. Keep the caller-mutation gate until the
  buffer carries the whole String surface.
- The `dup` tail walk uses `spstr_returns` as the record of "the scan already
  decided this answer is the buffer". Any future tail rewrite should read that
  set rather than re-deriving the decision, or the body and its call sites split.
- `shift`/`pop` with a non-Integer count (Ruby's `to_int` protocol, TypeError for
  a String) is still untranslated: the gate deliberately requires TY_INT/TY_BIGINT.
