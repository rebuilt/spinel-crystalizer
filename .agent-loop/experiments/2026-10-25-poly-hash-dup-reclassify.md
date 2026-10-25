# 2026-10-25 — `test_poly_recv_hash_dup` is poly boxing, not a dispatch typo

- Date: 2026-10-25 (iteration 8)
- Corpus key / file: `test_poly_recv_hash_dup` (DIFF, was `fixable`)
- Hypothesis from the inventory note: the program is misrouted through
  `sp_matchdata_get` because `cr_expr_may_matchdata` claims `Router.match(true)`
  (a user class method returning a Hash) as Regexp#match. Narrowing that should
  make it pass.
- Cheapest discriminating test: emit/build/diff the target after the narrowing,
  then the 18 emitted programs the change touches.

## What was found

1. **The MatchData false positive is real.** `cr_expr_may_matchdata`'s CallNode
   arm returned 1 for ANY call named `match`/`match?`. `Router.match(true)` is
   a user method, so `m[:path_params]` took `sp_matchdata_get`. Narrowing it to
   a call on a program class/module (or one the program defines on the receiver
   or as a bare method) is correct — the emitted call becomes
   `sp_poly_hash_index(m, :path_params)`.

2. **That alone does not fix the program.** It then fails to build:

   ```
   Error: undefined method '[]' for Symbol
     (compile-time type is (Hash(String, String) | Symbol))
   ```

   `first_value(h)` has an analyzer `TY_POLY` parameter, but `CR_POLY_BOXED` is
   **0**: poly parameters are emitted with no annotation and call arguments are
   not boxed, so Crystal infers `h` from the argument's *Crystal* type — the
   heterogeneous union produced by the hash literal
   `{ :controller => :a, :path_params => { "id" => "7" } }`.

3. **A boxed poly-index helper is not a local fix.** A prototype emitted
   `sp_poly_hash_index(recv, key)` for every poly Symbol/String-keyed read and
   appended an `SpValue`/`SpBox` overload. The target then built and printed
   `7`, but **4 baselined PASSes regressed** on the 18-program subset:

   ```
   PASS -> DIFF: test_issue_2903, test_poly_recv_aref_box_arm,
                 test_poly_recv_aref_str_key, test_struct_member_in_block
   BUILDFAIL -> PASS: test_nullable_poly_hash_arg_unbox,
                      test_return_unify_int_vs_pointer
   ```

   `test_issue_2903` is the clearest: `"01".chars.reduce(:a) { |s, c| T[s][c] }`
   accumulated a `Symbol`; the helper's boxed `SpValue` return widened the
   accumulator to `Symbol | SpValue`, so the next `T[s]` missed its key. Boxed
   results cannot substitute for concrete reads in typed flows.

## Conclusion: revert, reclassify structural

The change was reverted (tree clean against `7a5266794`). The row is
`poly-container / structural`: it needs poly boundary boxing (`CR_POLY_BOXED`),
which is the P22 rung the docs already call the sharpest inference gap. The
MatchData narrowing is a genuine bug fix but insufficient alone (it changes the
status DIFF→BUILDFAIL without a named refusal), so it is recorded in
`BLOCKERS.md` as part of the unblock experiment rather than landed on its own.

## Follow-up

`BLOCKERS.md` names the cheapest unblock: box one poly parameter and its call
site (`first_value`), add the `SpValue`/`SpBox` overload, and measure the
18-program poly-read subset — the four regressions above are the bar.
