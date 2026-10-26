# Goal: a working Ruby-to-Crystal cross-compiler

Spinel's Crystal backend reuses the parser and the whole-program analyzer and
emits Crystal instead of C. The point is a cross-compiler that turns supported
Ruby into Crystal whose observable behaviour matches CRuby.

## The non-negotiable gate

Every commit must satisfy all of these. The driver checks them independently;
the agent must not trust its own transcript over the scripts.

```sh
bash scripts/crystal_agent_gate.sh        # build + refusal + manifest + inventory + ledger
```

and, after a full corpus run:

```sh
bash scripts/crystal_corpus_gate.sh <run>/results.txt   # zero baseline-PASS regressions
bash scripts/crystal_diff_inventory.sh <run>/results.txt
```

A change may add PASSes, and may convert a DIFF or BUILDFAIL into an honest,
named refusal. It may never turn a baselined PASS into anything else.

## Milestones

Current baseline at the start of the loop (2026-10-24, committed tree):

```
PASS 850   DIFF 98 (30 fixable, 52 structural, 16 environmental)
BUILDFAIL 396   EXITDIFF 2   REFUSED 6593   (7,939 programs)
```

Working order: **M2 → M1 → M3 → M4**. M1 is a running measurement and may be
completed by M2 work; do not force it out of order.

- [ ] **M1 — 1,000 PASS, zero regressions.**
      Requires a loop-owned full corpus run and a deliberate re-baseline of
      `test/crystal_corpus_baseline.txt`. Record the new count here.
      Progress: **875 PASS** — re-baselines adopted 2026-10-25 from runs
      `20261025-031447` (857), `20261025-062345` (860), `20261025-090550` (864),
      `20261025-113742` (867), `20261025-142447` (869), `20261025-171140` (874)
      and `20261025-194611` (875); all with 0 regressions.

- [ ] **M2 — zero `fixable` rows in `test/crystal_diff_inventory.tsv` (30 today).**
      Top families at start: core-semantics (13), error-message-text (4),
      string-range (3), string-faces (2), printf-unsupported (2), plus six
      singletons. A row becomes PASS, or is reclassified with a written reason
      in `BLOCKERS.md`; reclassification is not a way to dodge a fix.
      Progress: iteration 1 clustered the 13 core-semantics rows (13 distinct
      causes) and closed `test_inject_symbol_op` (`inject(&:op)` fold), plus a
      BUILDFAIL→PASS on `test_inject_symbol_to_proc`. Iteration 2 closed
      `test_integer_times_as_expr` (value-position `times`). Iteration 3 closed
      `test_class_ordering_unrelated_nil` (three-valued class ordering folded at
      compile time). Iteration 4 closed `test_zip_block_unrelated_method` (zip
      block nil padding and pair Array). Iteration 5 closed
      `test_zip_range_stops_at_receiver` and `test_zip_range_word_ends` (lazy
      infinite bounds + `zip?`). Iteration 7 closed
      `test_masgn_const_array_unless_index` (out-of-range constant-array reads).
      Iteration 9 closed `test_hash_all_pattern` (Hash quantifier pattern
      semantics). Iteration 10 closed `test_string_clamp_ranges` and
      reclassified `test_string_multiply_overflow` environmental (CRuby 4.0.6
      oracle drift). Iteration 11 adopted the second full-corpus run (860).
      Iteration 12 closed `test_array_mul_negative_raises`, iteration 13
      `test_array_negative_index_too_small`, iteration 14
      `test_str_clamp_range_var`, iteration 15 `test_string_range_step_block`.
      Iteration 17 closed `test_string_upto_and_range`, iteration 18
      `test_string_to_i_signed_minimum`; iteration 19 reclassified
      `test_string_inspect_nonprint_unicode` structural (Unicode category
      table); iteration 20 closed `test_format_interp_binary`. The fourth
      re-baseline (iteration 21) left 14 fixable rows; iteration 22 closed
      `test_float_step_to_a`, iteration 23 `test_file_reopen_closed`; iteration
      24 reclassified `test_int_elem_operand_order` structural (nil-extension),
      iteration 25 reclassified `test_exception_backtrace_empty` environmental.
      The fifth re-baseline (iteration 26) left 10 fixable rows; iteration 27
      closed `test_inspect` (and a structural puts row as a bonus), iteration
      28 `test_matchdata_index_bounds`, iteration 29 `test_issue_2926`,
      iteration 30 `test_issue_3067`; iteration 32 reclassified
      `test_inject_symbol_root` structural (nil-boundary), iteration 33
      `test_format_binary` structural (formatter port), iteration 34
      `test_loop_bounded_index_read` structural (nil-extension), iteration 35
      closed `test_builtins_integer_digits_reopen` (Integer→Int reopen). The
      sixth re-baseline (iteration 31) left 6 fixable rows; the seventh
      (iteration 36) left 2, iteration 37 closed `test_at_exit_returns_proc` and
      iteration 38 `test_send_setter_returns_method_value`. **Zero real fixable
      rows remain**; the last inventory row clears at the iteration-40
      re-baseline, which will tick this box. Iteration 10 closed `test_string_clamp_ranges` and
      reclassified `test_string_multiply_overflow` environmental (CRuby 4.0.6
      oracle drift). `test_poly_recv_hash_dup` was reclassified structural at iteration 8
      (poly boundary boxing; see BLOCKERS.md). All baseline rows are removed on
      the next full-corpus re-baseline.

- [ ] **M3 — zero BUILDFAIL rows (393 at M3 start; 391 after iteration 39).**
      Each one is translated correctly, or refused by name at the Ruby line.
      Use `scripts/crystal_buildfail_survey.sh <corpus-run-dir>` to work the
      clusters from largest to smallest; a cluster's size is an upper bound on
      the PASS gain.

- [ ] **M4 — frozen acceptance set at 100%.**
      At M4 start, freeze the set into `.agent-loop/acceptance.txt`:
      every `test/crystal_*.rb` file, plus every key marked `PASS` in the
      then-current `test/crystal_corpus_baseline.txt`. Done when a full corpus
      run reports PASS for every key in that file and every frozen test file
      passes under `scripts/crystal_difference_test.sh` (or an equivalent
      explicit run). This is the milestone where "all tests pass" is literally
      true, by definition.

- [ ] **DONE —** all boxes above checked at HEAD, the gate green, the tree clean.
      Write `.agent-loop/DONE` so the driver exits 0.

## Bookkeeping contract

A green build is not a finished iteration. In the same commit:

1. regenerate `test/crystal_emission_manifest.txt` after any intentional
   emission change, and review that its diff names only the programs meant to
   change;
2. add/refresh the `test/crystal_diff_inventory.tsv` row for every new DIFF;
3. re-baseline `test/crystal_corpus_baseline.txt` only after a full corpus run;
4. append the phase entry to `docs/internals/crystal-backend.md`
   (phase, change, PASS count, regressions);
5. update `.agent-loop/STATE.md` and tick the milestone here.

## Stopping

The loop stops on: DONE plus a green gate, `.agent-loop/STOP`, the iteration
cap, three corpus cycles with no progress, or two consecutive corpus
regressions. Blocked items are parked in `BLOCKERS.md`, not silently dropped.
