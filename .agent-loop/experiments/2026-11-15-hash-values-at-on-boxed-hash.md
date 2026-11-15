# 2026-11-15 — `Hash#values_at`/`#fetch_values` on the BOXED hash (and what else that program needs)

Item from `STATE.md`'s `## NEXT`: close iteration 10's honesty debt —
`test/shift_slice_values_at_recv_root.rb` went REFUSED→BUILDFAIL when the
`Array#slice!` boxed-index rung lifted its refusal. The build error is
`sp_hash_values_at(table(), ["k5", "k1"])` where `table` is
`(1..40).to_h { |i| ["k#{i}", i*10] }`, i.e. the boxed carrier
`Hash(SpValue, SpValue)` (the emitter's `sp_to_h(a : Array) : Hash(SpValue, SpValue)`),
against the shipped
`def sp_hash_values_at(h : Hash(K, V), ks : Array(K)) forall K, V` — `K` cannot be
both `SpValue` and `String`.

## Experiment 1 — is route (a) (the boxed overload) ALL that program needs?

**Hypothesis** (the handoff's): the `ints.slice!((churn; 5..7))` seam is already
fixed by iteration 10, so the values_at overload is the last blocker.

**Method**: hand-patch the emitted `.cr` in dependency order and rebuild after
each piece (`/tmp/nix-shell.arlqqm/opencode/exp/vat/`), diff against
`test/shift_slice_values_at_recv_root.rb.expected`.

**Result — DISPROVED. The program has FOUR seams, three of them parked:**

| # | seam | patch that fixed it | status of the real rung |
| --- | --- | --- | --- |
| 1 | `sp_hash_values_at`/`sp_hash_fetch_values` key kind | the boxed overloads | **landed this iteration** |
| 2 | `def title = "abcdefghij".dup` emits a plain Crystal `String`, so `title.prepend` is `undefined method` | `SpStr.new("abcdefghij")` | parked: the mutable-String model for a METHOD TAIL dup (`cr_local_mutated_string` is local-only) |
| 3 | `title.prepend("XY", "Z")` — Ruby prepends each in order; `SpStr#prepend` takes one | `title().tap { \|t\| t.prepend("Z"); t.prepend("XY") }` (REVERSE order, verified `"XYZabcdefghij"`) | not landed — see below |
| 4 | `ints.shift(-1)`'s `rescue ArgumentError` prints Crystal's `Can't shift negative count`, Ruby's text is `negative array size` | — | `Array#shift(n)` error text (`sp_arr_new` has the Ruby text already, iteration 442) |

Piece 2 is the parked immutable/mutable-String model (97 programs), so the
program cannot PASS this iteration; the honest close for its BUILDFAIL is a
named refusal naming the REAL first build error after piece 1, i.e.
multi-argument `String#prepend` (line 47). Piece 3 was deliberately NOT
translated: the four other corpus programs that mention a multi-argument String
`prepend` (`mutator_value_forms_bang_nil`, `string_append_chain_prepend`,
`string_mutator_receiver_once`, `string_plain_mutator_result_kept`) are all
baseline-REFUSED, so a fold would trade four honest refusals for four
next-seam BUILDFAILs.

## Experiment 2 — does the boxed overload compile, and does it answer Ruby?

Two probes, built `--release` and diffed against live CRuby 4.0.9:

- `probe2.rb` (boxed): `table = (1..40).to_h { |i| ["k#{i}", i*10] }`, then
  `values_at((churn; "k5"), "k1")`, `fetch_values(...)` with a parenthesised
  sequence argument, `values_at("k5", "nope")`, and the `fetch_values` miss read
  through `rescue KeyError` printing `e.message`, `e.key`, `e.receiver.class`.
  Emitted at HEAD with the new arm: `[50, 10]`, `[50, 10]`, `[50, nil]`,
  `key not found: "nope"`, `"nope"` — all byte-identical to CRuby. The one
  residual is `e.receiver.class`: CRuby `Hash`, emitted `SpValue`.
- `probe3.rb` (the TYPED hash, same three reads): the residual is **identical**
  (`Hash` vs `SpValue`) — the shipped `sp_hash_fetch` sets
  `e.sp_receiver = sp_box(h)` the same way. So it is the parked class-value
  rendering item, NOT a divergence this rung introduces.

Key detail the iteration-18 attempt hit: boxing the keys at the CALL SITE makes
the miss arm write `e.sp_key = k` with an `SpValue`
("expected argument #1 to 'KeyError#sp_key=' to be (Bool | Float64 | Int64 |
String | Symbol | Nil), not SpValue"). So the raw keys stay at the call site and
the helper boxes them itself, filling `KeyError#key` through
`sp_hash_key_field(k)` — the helper `sp_hash_fetch_any`'s miss arm already uses.

## Experiment 3 — overload ambiguity vs a distinct name

`sp_hash_fetch_any` already ships the pair
`(h : Hash(K, V), k)` + `(h : Hash(SpValue, SpValue), k)`, so a same-name
overload looked safe. A hand patch with the same names DID compile — but for a
pinned boxed local (`cr_recv_pin_kind == 2`) the call site boxes each key, and
the more specific receiver overload would then win and re-create iteration 18's
`sp_key=` error. Kept DISTINCT names (`sp_hash_values_at_boxed`,
`sp_hash_fetch_values_boxed`) so the pinned path's emission is untouched.

## Blast radius (measured)

Both helpers ride their OWN `uses_hash_values_at_boxed` /
`uses_hash_fetch_values_boxed` flags: with them inside the already-shipped
`uses_hash_values_at` / `uses_key_error_key` blocks, every typed-helper program
re-emitted. Full manifest regeneration:

- shared-block version: 2 rows move — the target (emitted→`-`) **and the
  baselined PASS `test_share_strings_prepend_override`**, which the prepend
  refusal was eating (its `class String; def prepend(a, b)` reopen is not visible
  to the block's `cr_user_method_ok` guard). Fixed with
  `!cr_any_method_named(g, name)`.
- final version: **exactly ONE row** — `test_shift_slice_values_at_recv_root`
  emitted→`-`. 2,131 emitted / 7,028 refused (was 2,132 / 7,027).

A REFUSED program is never compiled, and no other program's emitted bytes
changed, so nothing else can move. Targeted 10-program subset through
`scripts/crystal_corpus.sh`: 7 PASS / 3 REFUSED, every row equal to the
baseline (the two typed-helper users `hash_values_at_appending_block` and
`hash_values_at_fetch_values` hold PASS; `share_strings_prepend_override` holds
PASS; the array multi-argument `prepend` users `array_local_append_prepend_widen`
and `array_conformance_batch5` are untouched — `Array#prepend` is the `unshift`
rename, and the gate sits inside the maybe-SpStr mutator block).

Only two corpus programs emit the typed hash helpers at all, so the boxed
spelling's blast radius is the target alone.

## Ledger

`PASS 1,988 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 109 / REFUSED 7,028` expected at
the next driver run (BUILDFAIL −1, REFUSED +1, no PASS move): the program is
back to the REFUSED row `test/crystal_corpus_baseline.txt` already records, so
the debt is closed.

## Next-seam notes worth keeping

- `def m = "lit".dup` (method TAIL) is the mutable-String model's method-shaped
  hole: the mutator-call predicates already treat the call as may-be-SpStr
  (`sp_mut_insert(title(), …)`, `sp_str_slice_bang_i(title(), …)`), but the
  body still emits `"lit".dup()`, a Crystal `String`. Whatever lands the tail
  rung must keep both halves consistent, or a mutator helper gets a `String`
  receiver it renders wrong.
- Ruby's `prepend(*strings)` order is FORWARD (`"a"` then `"b"` gives `"ab"+s`),
  so an in-place `SpStr` chain must run BACKWARDS. `sp_concat_n` is the natural
  place to grow a `_prepend` sibling.
- `Array#shift(n)`/`pop(n)` negative count: Crystal's text is
  `Can't shift negative count`; Ruby's is `negative array size` (already spelled
  by `sp_arr_new`, iteration 442).
