# Loop state

Last updated: 2026-10-25 (iteration 8: one row reclassified)
Base commit: `7a5266794` (iteration 7: out-of-range constant-array reads)
Current milestone: **M2 — zero `fixable` DIFF rows** (26 fixable, 52 structural)
Status: **iteration 8 landed, gate green.** `test_poly_recv_hash_dup` was
measured to need poly boundary boxing, not a dispatch fix; it is reclassified
structural with a written reason and an unblock experiment in `BLOCKERS.md`.
No source changed and no baseline PASS moved.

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


## Baseline (committed state; re-baselined 2026-10-25)

```
PASS 857   DIFF 94 (27 fixable, 51 structural, 16 environmental)
BUILDFAIL 393   EXITDIFF 2   REFUSED 6593   (7,939 programs)
```

Adopted from `.agent-loop/corpus/20261025-031447` (driver run after iteration 5;
`corpus-gate: PASS, 0 regressions`). The previous checkpoint baseline was
`PASS 850 / DIFF 98 / BUILDFAIL 396`.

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
and each has its own seam. **Iterations 1–7** closed `test_inject_symbol_op`
(block-argument operator fold), `test_integer_times_as_expr` (value-position
`times`), `test_class_ordering_unrelated_nil` (constant-folded three-valued
class ordering), `test_zip_block_unrelated_method` (zip block nil padding and
pair Array), `test_zip_range_stops_at_receiver` + `test_zip_range_word_ends`
(lazy infinite bounds + stdlib `zip?`), and `test_masgn_const_array_unless_index`
(out-of-range constant-array reads). Iteration 6 was the full re-baseline;
iteration 8 reclassified `test_poly_recv_hash_dup` as structural (poly boundary
boxing, measured regressions — see `BLOCKERS.md`). Experiment notes for each are
in `.agent-loop/experiments/`. Remaining fixables, cheapest first:

1. `test_hash_all_pattern` — `Hash#all?(pattern)` compares against a Tuple;
   runtime helper. **Next item.**
2. `test_at_exit_returns_proc` — Proc is not a first-class `SpValue`; returning
   the registered Proc is a value-model change.
3. `test_builtins_integer_digits_reopen` — poly-Integer reopen dispatch.
4. `test_issue_2926` / `test_issue_3067` — poly `.round(ndigits)` / Float
   `Range#bsearch` protocol.
5. `test_send_setter_returns_method_value` — analyzer folds `send(:x=, v)` and
   `x = v` into one node, so the emitter cannot give assignment-syntax its RHS
   value without breaking the `send` forms (documented P22u decision).
6. `test_loop_bounded_index_read` — growing `Array(Int64)` write raises; Ruby
   nil-fills, a representation change.

Then the other families: **error-message-text (4 rows)** (likely one shared
formatter), **string-range (3)**, **string-faces (2), printf-unsupported (2)**,
and the singletons (`exception-render`, `float-math`, `fs-engine`,
`inspect:generic`, `operand-order`, `regexp`).

A row that is genuinely structural is reclassified only with a written reason in
`BLOCKERS.md`; it then leaves the M2 count.

## Corpus re-baseline debt

**Cleared at iteration 6.** `test/crystal_corpus_baseline.txt` is the
2026-10-25 run; the six fixed rows are gone and the two new DIFFs
(`test_inject_symbol_root`, `test_poly_recv_hash_dup`) are classified. The next
driver corpus run (after iteration 10) is the next re-baseline opportunity.

## Open questions

- An **unbounded** dynamic index into a known-length constant array
  (`TABLE[i]` with i out of range) still raises instead of answering nil, since
  making every such read nilable (`T?`) would break in-range arithmetic. A
  typed `at`-style helper or an explicit nil bit is the value-model question;
  iteration 7 deliberately stopped at literal / `&`-bounded indices.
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

Iteration 9: `test_hash_all_pattern`. Experiment: emit/build/diff the target;
decide between a runtime helper (compare the yielded `{k, v}` Tuple with the
pattern Array element-wise) and lowering `all?(pattern)` / `any?` / `none?` /
`one?` to a block. Check every `hash_*` / `*_pattern*` baseline PASS first.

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
| 11 | 2026-10-25 | iteration 6: full-corpus re-baseline | adopted run `20261025-031447`; 0 PASS regressions; gate green | **857** | 7 verified gains + 2 BUILDFAIL→DIFF (`inject_symbol_root` expected; `poly_recv_hash_dup` stale-baseline build + pre-existing matchdata misdispatch, now filed fixable). Inventory 94 (27 fixable/51 structural/16 environmental). |
| 12 | 2026-10-25 | iteration 7: out-of-range constant-array reads | 1 PASS gained, 0 regressions; gate green | 858* | `masgn_const_array_unless_index` DIFF→PASS (literal and `i & k`-bounded indices take Crystal `[]?`); 38-file masgn/const-array subset shows only that transition; manifest changed only that program. *Subset count, not a re-baseline. |
| 13 | 2026-10-25 | iteration 8: `poly_recv_hash_dup` triage | reclassified structural; no source change; gate green | 857 | MatchData false positive on a user `match` confirmed, but the program then needs poly boundary boxing (`CR_POLY_BOXED` 0). A boxed poly-index prototype fixed it and regressed 4 PASSes (issue_2903, poly_recv_aref_box_arm, poly_recv_aref_str_key, struct_member_in_block), so it was reverted. |
