# Loop state

Last updated: 2026-10-25 (iteration 5 landed)
Base commit: `863a774d4` (iteration 4: zip block nil padding)
Current milestone: **M2 — zero `fixable` DIFF rows** (30 committed rows; 25 real after iterations 1–5)
Status: **iteration 5 landed, gate green.** Five frontier items fixed (plus one
structural zip DIFF), no baselined PASS regressed. The driver's next corpus run
is the first re-baseline opportunity.

## Before iteration 1

The checkpoint commit was gated green (`GATE: green`): build, refusal gate,
emission manifest (7,939 programs / 1,346 emitted), and DIFF inventory (98 DIFFs
classified).

Five bootstrap turns failed before doing any work. Two were the agent model pin
being absent; the next three exposed a second problem: **a session stores its
own selected model**, and `ses_crystalizerloop` had been created with the
workspace default `iceman-contributor-free` (free, trains on request data, which
the workspace privacy policy rejects). Selecting the pinned agent does not
change a session's model, so the pin was ignored. Fixes:

- `.opencode/agents/crystalizer.md` pins
  `model: opencode-go/deepseek-v4.1-flash#high` (paid, non-training; probed OK);
- the driver resolves that pin from the agent file and passes `--model` on
  **every** turn (`LOOP_MODEL` still wins);
- the poisoned `ses_crystalizerloop` session was deleted, so the next turn
  creates a fresh session;
- `scripts/agent_loop.sh --dry-run` prints the resolved agent/model/session
  before any turn is spent;
- the driver exits 5 after 3 consecutive failed turns.

The tree must be clean before starting:

```sh
bash scripts/agent_loop.sh --dry-run
LOOP_MAX_ITERS=40 bash scripts/agent_loop.sh
```


## Baseline (committed state at bootstrap)

```
PASS 850   DIFF 98 (30 fixable, 52 structural, 16 environmental)
BUILDFAIL 396   EXITDIFF 2   REFUSED 6593   (7,939 programs)
```

Full corpus results from the driver land in
`.agent-loop/corpus/<timestamp>/results.txt`; the gate verdict is in
`corpus-gate.txt` in the same directory, and the pass/fail history is
`corpus/history.tsv`. `crystal_buildfail_survey.sh` takes that directory.

## Frontier queue (M2, in order)

Rebuild the list with:

```sh
awk -F'\t' '$3=="fixable"' test/crystal_diff_inventory.tsv | sort -k2
```

**Iteration 1 result: the 13 `core-semantics` rows do NOT share causes.** Each
was emitted/built/diffed against CRuby (`.agent-loop/experiments/2026-10-24-core-semantics-clustering.md`)
and each has its own seam. `test_inject_symbol_op` is now PASS
(`inject(&:op)` block-argument fold); its inventory row stays until the next
full-corpus re-baseline, because the inventory is checked against the committed
baseline. **Iteration 2** closed `test_integer_times_as_expr` (value-position
`times`; `experiments/2026-10-25-times-value-position.md`). **Iteration 3**
closed `test_class_ordering_unrelated_nil` (constant-folded three-valued class
ordering; `experiments/2026-10-25-class-ordering-unrelated-nil.md`). **Iteration
4** closed `test_zip_block_unrelated_method` (zip block nil padding and pair
Array; `experiments/2026-10-25-zip-block-nil-padding.md`). **Iteration 5**
closed `test_zip_range_stops_at_receiver` and, in the same emission,
`test_zip_range_word_ends` (lazy infinite bounds + stdlib `zip?` padding;
`experiments/2026-10-25-zip-range-lazy-pad.md`). Real remaining `core-semantics`
fixables, cheapest first:

1. `test_masgn_const_array_unless_index` — out-of-range/negative constant-array
   reads emit Crystal `[]` (raises / nil for `-1`) instead of Ruby's nil / from-end.
   **Next item.**
2. `test_hash_all_pattern` — `Hash#all?(pattern)` compares against a Tuple;
   runtime helper.
3. `test_at_exit_returns_proc` — Proc is not a first-class `SpValue`; returning
   the registered Proc is a value-model change.
4. `test_builtins_integer_digits_reopen` — poly-Integer reopen dispatch.
5. `test_issue_2926` / `test_issue_3067` — poly `.round(ndigits)` / Float
   `Range#bsearch` protocol.
6. `test_send_setter_returns_method_value` — analyzer folds `send(:x=, v)` and
   `x = v` into one node, so the emitter cannot give assignment-syntax its RHS
   value without breaking the `send` forms (documented P22u decision).
7. `test_loop_bounded_index_read` — growing `Array(Int64)` write raises; Ruby
   nil-fills, a representation change.

Then the other families: **error-message-text (4 rows)** (likely one shared
formatter), **string-range (3)**, **string-faces (2), printf-unsupported (2)**,
and the singletons (`exception-render`, `float-math`, `fs-engine`,
`inspect:generic`, `operand-order`, `regexp`).

A row that is genuinely structural is reclassified only with a written reason in
`BLOCKERS.md`; it then leaves the M2 count.

## Corpus re-baseline debt (next full run)

`test/crystal_corpus_baseline.txt` is still the checkpoint baseline. The next
full loop-owned corpus run must, in the same commit that adopts its results:

- delete the `test_inject_symbol_op` row (DIFF→PASS);
- delete the `test_integer_times_as_expr` row (DIFF→PASS);
- delete the `test_class_ordering_unrelated_nil` row (DIFF→PASS);
- delete the `test_zip_block_unrelated_method` row (DIFF→PASS);
- delete the `test_zip_range_stops_at_receiver` row (DIFF→PASS);
- delete the `test_zip_range_word_ends` row (DIFF→PASS; it was dispositioned
  `structural`/`crash:overflow`, so this is a bonus beyond M2);
- add a row for `test_inject_symbol_root` (BUILDFAIL→DIFF; positional seedless
  symbol fold over an empty receiver, Crystal `reduce` raises where Ruby is nil);
- expect `test_inject_symbol_to_proc` BUILDFAIL→PASS (no row existed).

## Open questions

- A class held in a variable (`k = Dog; k < Cat`) still emits Crystal's native
  false for unrelated classes. A nilable helper is possible now that conditions
  accept `Bool?`, but the operand types are `TY_CLASS` and the class id may be
  dynamic; check `class_ancestor_tests_dynamic` emission before designing.
- Does a seedless symbol fold (`arr.inject(:+)`) over a possibly-empty receiver
  have to answer nil? Ruby does; Crystal's `reduce` raises, and `reduce?` widens
  the result. Cheap experiment: emit `reduce?` for the seedless fold on an
  unknown receiver and build `inject_symbol_root` + `inject_symbol_to_proc`
  (`inter.length` must still compile). If the widening breaks the latter, the
  fix needs a typed fold, not a one-line change.

## Next item

Iteration 6: **re-baseline from the driver's full corpus run first** (it runs
after iteration 5): adopt `results.txt`, apply the re-baseline debt above,
regenerate nothing else, and record the true PASS count. Then continue with
`test_masgn_const_array_unless_index`: experiment on out-of-range and negative
constant-array reads (`LUT[5]`, `LUT[-1]`) — the analysis knows the literal
length, so an in-range read can stay `[]`, an out-of-range one is `nil`, and a
negative one counts from the end.

## Recent iterations

| # | date | item | result | PASS | notes |
|---|------|------|--------|------|-------|
| 1 | 2026-10-24 | bootstrap | provider error, no work | 850 | `iceman-contributor-free` blocked by workspace privacy policy |
| 2 | 2026-10-24 | bootstrap | provider error, no work | 850 | same; model pinned to `opencode-go/deepseek-v4.1-flash#high` |
| 3–5 | 2026-10-24 | bootstrap | provider error, no work | 850 | pinned agent still used the session's stored model; driver now passes `--model` every turn, stale session deleted |
| 6 | 2026-10-25 | iteration 1: `core-semantics` clustering + `inject(&:op)` fold | 2 PASS gained, 0 regressions; gate green | 852* | `inject_symbol_op` DIFF→PASS, `inject_symbol_to_proc` BUILDFAIL→PASS, `inject_symbol_root` BUILDFAIL→DIFF (empty positional fold). *Subset count, not a re-baseline; full corpus count still 850 until the driver's run. |
| 7 | 2026-10-25 | iteration 2: value-position `Integer#times` | 1 PASS gained, 0 regressions; gate green | 853* | `integer_times_as_expr` DIFF→PASS; manifest changed only the four value-position `times` sites, all re-run (2 PASS, 1 unchanged BUILDFAIL). *Subset count, not a re-baseline. |
| 8 | 2026-10-25 | iteration 3: three-valued `Class#<` fold | 1 PASS gained, 0 regressions; gate green | 854* | `class_ordering_unrelated_nil` DIFF→PASS; 291-file `class_*`/`module_*` subset showed exactly that transition; manifest changed only that program. *Subset count, not a re-baseline. |
| 9 | 2026-10-25 | iteration 4: zip block nil padding + pair Array | 1 PASS gained, 0 regressions; gate green | 855* | `zip_block_unrelated_method` DIFF→PASS; manifest changed exactly 3 programs, all re-run (`zip_block_tuples` PASS stays PASS, `zip_block_nil_elem` DIFF stays DIFF). *Subset count, not a re-baseline. |
| 10 | 2026-10-25 | iteration 5: lazy infinite bounds + `zip?` padding | 2 PASS gained, 0 regressions; gate green | 857* | `zip_range_stops_at_receiver` DIFF→PASS and `zip_range_word_ends` DIFF→PASS (bonus, structural row); manifest changed exactly 3 programs, all re-run. *Subset count, not a re-baseline. |
