# Loop state

Last updated: 2026-10-24 (loop bootstrap, before iteration 1)
Base commit: `31591456b`
Current milestone: **M2 — zero `fixable` DIFF rows** (30 today)
Status: **not started** — the working tree still carries a manual session's WIP.

## Before iteration 1

The tree is dirty: the manual session's modified files (emitter, runtime, corpus
scripts, baseline, docs) plus the new loop files. The driver refuses to start on
a dirty tree. Checkpoint the manual work first, on a branch the loop owns:

```sh
git switch -c crystal/agent-loop
git add -A
git commit -m "checkpoint: crystal backend WIP before autonomous loop"
bash scripts/crystal_agent_gate.sh          # must be green before the loop starts
```

If that gate is red, fix it by hand first: iteration 1 has no business debugging
a pre-existing red tree.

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
| — | — | bootstrap | files created | 850 | gate not yet run on this tree |
