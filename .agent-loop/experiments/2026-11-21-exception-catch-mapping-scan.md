# Is the exception-catch refusal's stated reason still what breaks? (mapping NoMethodError/TypeError/NameError/RangeError rescue clauses)

- Date: 2026-11-21 (iteration 1 of the 2026-11-21 run)
- Corpus keys / files: the 166 programs whose SOLE obstacle is the catch-side
  refusal (`test/crystal_*` from `/tmp/opencode/exp/n29/logs/sole.tsv`, matched
  on `no Crystal equivalent to catch`): 93 `NoMethodError`, 45 `TypeError`,
  20 `NameError`, 8 `RangeError`.
  Work dir `/tmp/opencode/exp/n34` (`set/<name>.cr|.bin|.ref|.out|.goterr|.build`,
  `scan.txt` = the per-program verdicts, `run_one.sh`/`scan_one.sh` = the harness).
- Hypothesis (the driver's, from the refusal text at `src/codegen_crystal.c`
  14388-14395): the clause cannot be mapped because "the exception a builtin
  operation raises is not Ruby's class at every site, so a rescue clause that
  mapped it would silently miss" — i.e. Crystal's `NilAssertionError` where Ruby
  raises `NoMethodError`.
- Cheapest discriminating test: stop refusing the clause (temporary
  `if (0 && cn && cr_exc_declared_class(...))` at 14384 — NEVER committed),
  emit all 166, build, run each against CRuby; then hand-patch the emitted
  clause into the run-time name test the handoff named
  (`rescue e` + `raise e unless sp_ruby_class_name(e) == "<Class>"`, with the
  `NameError` arm accepting `NoMethodError` too) and re-run.
- Command(s):
  ```sh
  # temp edit + rebuild
  sed -i 's/if (cn && cr_exc_declared_class(g, nm)) cn = NULL;/if (0 \&\& cn \&\& cr_exc_declared_class(g, nm)) cn = NULL;/' src/codegen_crystal.c
  make -j"$(nproc)" bin/spinel
  grep "equivalent to catch" /tmp/opencode/exp/n29/logs/sole.tsv | cut -f1 \
    | sed 's/^test_/test\//; s/$/.rb/' > /tmp/opencode/exp/n34/list.txt
  ls /tmp/opencode/exp/n34/set/*.cr | xargs -P 8 -n1 /tmp/opencode/exp/n34/scan_one.sh > /tmp/opencode/exp/n34/scan.txt
  # name-test form, three programs
  python3 <regex rewrite "rescue v : NoMethodError" -> "rescue v / raise v unless sp_ruby_class_name(v) == ..."> 
  crystal build --release -o <n>.nt.bin <n>.nametest.cr   # then diff vs `ruby test/<n>.rb`
  ```
- Result:
  - naive mapping (clause -> the emitter's declared Ruby exception class):
    **16 PASS / 38 DIFF / 112 BUILDFAIL** out of 166.
  - 112 BUILDFAIL are a *second, unrelated Crystal type error* — the sole-obstacle
    histogram only counts the emitter's own `spinel-crystal-why:` reasons, so
    Crystal type errors (`undefined method 'size' for Nil`, `expected argument
    #N to 'sp_box'`, `Enumerable#sum` over a union, …) are invisible to it.
  - the 38 DIFFs, by what actually happens (from the binary's stderr + the diff):
    - 12 die with an **uncaught `IndexError` (`Index out of bounds`)** — the
      parked nil-extension array model (`elem_read_past_end_nil`,
      `boxed_index_elements_passed_strict`, `format_nullable_element_arg`,
      `string_bang_nil_local_raises`, `sub_poly_pattern_rules`, and the whole
      `ptr_array_nil_elem_{read,store}_{begin,case,elsif_ladder}` family): Ruby
      answers nil for the past-the-end / gap element, so no exception reaches
      the clause at all;
    - 7 die with an uncaught exception of some other Crystal class where Ruby's
      raise is not modelled at that site (`issue_3066`,
      `range_beginless_float_max_n`, `range_sum_endless_wave10`,
      `str_concat_raise_operand` = ArgumentError; `numeric_subclass_float_arg`
      = TypeError; `poly_int_overflow_raises` = OverflowError;
      `start_with_regexp_value` = SpNamedError);
    - 19 print a different answer because the emitted program **never raises
      where CRuby raises**, or renders the raise differently:
      `const_self_ref_raises_name_error` ("uninitialized constant App::APP" vs
      "no raise"), `module_private_attr_reader` +
      `module_function_include_private_copy` (a private call must raise
      NoMethodError), `class_eval_text_call_before_def_raises` +
      `boxed_struct_size` + `unreferenced_class_switch_callers` (`allocate` on a
      module) + `nil_guard_post_test_loop` (a call on a nil element answers
      nil/0/`typeof(v)` instead of raising), `const_computed_deferred_early`
      (a `const_get` miss answers a value), `int_min_overflow_raises` +
      `str_to_i_overflow` + `string_to_i_overflow_raises` (the parked 64-bit
      overflow family), `poly_step_blockless` (Iterator inspect),
      `boxed_struct_size`, `issue_3066`, and
      `poly_string_transform_foreign_receiver_raises`, whose single line is
      `NoMethodError (for an instance of NilClass)` where Ruby prints
      `NoMethodError (for nil)` — the `ljust`/`rjust`/`center` arms at
      `codegen_crystal.c`'s `sp_strx_any` prelude block render
      `"for an instance of #{sp_ruby_class_name(s)}"` instead of routing the
      receiver through `sp_nmethod_recv_name` (which nil/true/false-correctly
      answers "nil"/"true"/"false");
    - **0 DIFFs are caused by the clause catching the wrong class or missing a
      class it should have caught.** No `NilAssertionError` appears anywhere in
      the 166: the nil-receiver call sites already go through `sp_nil_recv`,
      which raises the emitter's own `NoMethodError` with Ruby's message text
      (`test/array_each_nil_receiver_raises`, which prints `e.message` twice,
      is byte-identical to CRuby).
  - the hand-patched **name-test form is behaviourally identical** on all three
      probes: `array_each_nil_receiver_raises` stays byte-identical to CRuby,
      `ptr_array_nil_elem_read_begin` and `elem_read_past_end_nil` keep the same
      diff (their cause is the raise that never reaches the clause). Catching
      `Exception` and testing `sp_ruby_class_name` therefore buys nothing over
      the class mapping — it can only add divergence (a Crystal class whose
      name happens to match).
- Conclusion: **discard as a single arm.** The catch side is faithful at this
  HEAD — the refusal's stated reason is out of date — but the arm cannot be
  gated: what separates the 16 PASS from the 38 DIFF is "the program's other
  raise sites happen to be modelled", which no static predicate over the clause
  or its body can prove. Landing it would be +16 PASS for 38 REFUSED->DIFF, i.e.
  38 new hidden divergences and 38 inventory rows. (Matches iteration 964's
  17 gains / 42 wrong answers over the 201-program version of this set.)
- Follow-up (the real unblock, biggest first, each a separate rung):
  1. the parked **nil-extension array element model** — 12 of the 38 DIFFs and
     the same wall the `Index out of bounds` cluster keeps hitting;
  2. the **missing-raise arms**: private-method call -> NoMethodError,
     `allocate`/`new` on a module, a `const_get`/self-referential constant
     miss -> NameError, a call on a nil container element -> NoMethodError;
  3. the **nil/bool receiver name** in the `sp_strx_any` ljust/rjust/center
     arms and the `typeof(v)` spelling at `codegen_crystal.c:82`-style sites —
     a latent divergence today (the arms live in baselined PASS programs
     `test_boxed_transform_poly_answer` and `test_issue_3222`; probe: a nil
     receiver reaching one of those `else raise` arms);
  4. only then re-measure this set; and when the arm finally lands, correct the
     refusal text (the `to catch` message's reason), noting
     `scripts/crystal_reject_test.sh:68` pins only the prefix
     `the exception class 'TypeError' has no Crystal equivalent`, which both
     spellings keep.

## Follow-up measurements in the same turn (what the frontier actually is)

Two hypotheses were killed while re-pointing `## NEXT`.

**The `an instance of <Class>` receiver-name rendering is not a PASS item.** Every
corpus program whose CRuby output contains that phrase was collected
(`grep -rl "an instance of" test --include='*.expected'` -> 229 `.rb` sources after
stripping the suffix and dropping `poly_recv_int_iterators`, which is a ledger test)
and each was classified against `test/crystal_corpus_baseline.txt` and re-emitted with
`SPINEL_CRYSTAL_WHYS=1`:

| measurement over the 229 | count |
| --- | --- |
| REFUSED in the baseline | 221 |
| PASS in the baseline | 4 (`boxed_dig_splat_keys`, `boxed_dir_inspect`, `boxed_range_step`, `boxed_tms_times`) |
| not in the corpus (ledger / other dirs) | 4 |
| emits cleanly at HEAD | 4 |
| refused on exactly ONE obstacle | 18 (13 of them the catch mapping) |
| refused on two or more obstacles | 207 |

So the 39 `for an instance of #{v.class}` arms in the prelude are exercised by no
program that builds today, and the 4 PASS programs print the phrase exactly as CRuby
does: the rendering is latent work for the parked rung, not a DIFF to close. (The 207
multi-obstacle programs name sockets, `Thread`/`Fiber`, `Enumerator` constants and the
`class`-value model among their obstacles.)

**The largest non-parked bucket split by method name.** The 359-strong
`method 'X' is not in the Crystal subset` bucket is 119 distinct names: 39 `method`
(Method objects), 38 `proc`, 31 `Rational`, 22 `class`, 18 `Complex`, 15 `ffi_func`,
10 `define_method`, 8 `lambda`, then a long tail. All four of `Rational`/`Complex`/
`proc`/`method` are REFUSED for every member. `Rational` is the cheapest: 31 programs,
and `struct SpRational` / `sp_rat_make(n, d)` / Ruby's `(n/d)` inspect already exist
(iteration 888), so the rung is the `Kernel#Rational` call arm plus the arithmetic the
members actually call. It is `## NEXT` item 1.
