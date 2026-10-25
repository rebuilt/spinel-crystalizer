# Loop state

Last updated: 2026-10-24 (loop bootstrap; model/session issue diagnosed and fixed)
Base commit: `521b711f8` (checkpoint: crystal backend WIP + autonomous loop)
Current milestone: **M2 — zero `fixable` DIFF rows** (30 today)
Status: **ready** — checkpoint gate is green; iteration 1 has not run yet.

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

1. **core-semantics (13 rows).** The largest cluster and the best PASS-per-risk
   bet. Group by root cause before coding; likely two or three causes:
   `test_zip_range_stops_at_receiver`, `test_zip_block_unrelated_method`,
   `test_send_setter_returns_method_value`, `test_inject_symbol_op`,
   `test_integer_times_as_expr`, `test_loop_bounded_index_read`,
   `test_at_exit_returns_proc`, `test_hash_all_pattern`, `test_issue_2926`,
   `test_issue_3067`, `test_masgn_const_array_unless_index`,
   `test_builtins_integer_digits_reopen`, `test_class_ordering_unrelated_nil`.
2. **error-message-text (4 rows).** Almost certainly one shared message
   formatter; cheap if so: `test_array_mul_negative_raises`,
   `test_array_negative_index_too_small`, `test_string_clamp_ranges`,
   `test_string_multiply_overflow`.
3. **string-range (3 rows).** One family: `test_str_clamp_range_var`,
   `test_string_range_step_block`, `test_string_upto_and_range`.
4. **string-faces (2), printf-unsupported (2).**
5. **Singletons:** `test_exception_backtrace_empty` (exception-render),
   `test_float_step_to_a` (float-math), `test_file_reopen_closed` (fs-engine),
   `test_inspect` (inspect:generic), `test_int_elem_operand_order`
   (operand-order), `test_matchdata_index_bounds` (regexp).

A row that is genuinely structural is reclassified only with a written reason in
`BLOCKERS.md`; it then leaves the M2 count.

## Open questions

None yet. Add every design question here (with the experiment that would settle
it) so it survives compaction.

## Next item

Iteration 1: cluster the 13 `core-semantics` DIFFs by root cause. Run each
program through emit/build/compare, record the actual divergence, and write the
clustering to `experiments/` before touching the emitter. Then fix the group
with the largest shared cause.

## Recent iterations

| # | date | item | result | PASS | notes |
|---|------|------|--------|------|-------|
| 1 | 2026-10-24 | bootstrap | provider error, no work | 850 | `iceman-contributor-free` blocked by workspace privacy policy |
| 2 | 2026-10-24 | bootstrap | provider error, no work | 850 | same; model pinned to `opencode-go/deepseek-v4.1-flash#high` |
| 3–5 | 2026-10-24 | bootstrap | provider error, no work | 850 | pinned agent still used the session's stored model; driver now passes `--model` every turn, stale session deleted |
