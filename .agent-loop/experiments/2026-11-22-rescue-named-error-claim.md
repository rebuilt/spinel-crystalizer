# 2026-11-22 — catching Ruby's own exception classes (`rescue NoMethodError`)

Item: the frontier's largest coherent REFUSED bucket, 94 sole-obstacle programs
whose only obstacle is `the exception class 'NoMethodError' has no Crystal
equivalent to catch` (+20 whose only obstacle is the `NameError` twin). The
refusal is item 964's, measured at 17 gains / 42 wrong answers, and it says why:
the exception a builtin operation raises is not Ruby's class at every site
(`.not_nil!` is `NilAssertionError` where Ruby raises NoMethodError, a store is
`TypeCastError` where Ruby raises TypeError), so a clause that mapped the name
would silently miss.

## Hypotheses

* **H1** — mapping the clause to the emitter's own class is enough (V1: the item
  964 shape).
* **H2** — the failure is that Crystal REJECTS an exception whose type is outside
  the clause's declared carrier, so the clause must carry the emitter's class
  **AND** `SpNamedError`; and over-catch (the clause's Crystal hierarchy is
  `Exception`) is fixed by a re-raise GUARD on the exception's Ruby NAME.

## Experiment

Two implementations, each built and run over the 114-program list
(`/tmp/opencode/nm114.txt` = the 94 + the 20 `NameError`-only programs, derived
from `~/.cache/andlocal/sole.txt`), compared against the COMMITTED baseline:

```sh
bash scripts/crystal_corpus.sh /tmp/opencode/nm114.txt /tmp/opencode/nm114v2 8
```

V2 is kept as a patch: `2026-11-22-rescue-named-error-claim.patch` (176 lines,
applies to `src/codegen_crystal.c` at this HEAD). Its three pieces:
`cr_exc_claims_clause()` (every operand is a class the emitter DECLARES), the
rescue HEAD as `<Cls> | … | SpNamedError`, and the guard
`raise <bind> unless sp_exc_named?(<bind>, "Name") || …` emitted after the head,
with a `uses_exc_catch`-gated prelude `SP_EXC_CATCH_PARENT` (Ruby's parent chain
BY NAME, including the alias rows `Exception => StandardError` — Crystal's
`Exception` is the emitter's spelling of Ruby's `StandardError` — and
`IO::EOFError => EOFError`) plus `sp_exc_named?`, which walks that table from
`sp_exc_name(e)`.

## Results

| | REFUSED | BUILDFAIL | DIFF | PASS |
|---|---|---|---|---|
| baseline (refused) | 114 | 0 | 0 | 0 |
| V1 (class alone) | 20 | 66 | 20 | 8 |
| V2 (carrier + guard) | 20 | 66 | 20 | 8 |

0 PASS regressions in both. The gains are
`array_each_nil_receiver_raises`, `array_unresolved_inspect_no_segv`,
`attr_write_boxed_dispatch`, `call_on_method_nil_result_stmt`,
`interpolated_inspect_under_subclass_overrides`, `issue_3060`,
`kernel_reopen_private_by_name`, `nil_narrowing_nil_typed_write` — all REFUSED→PASS.

V2 is CORRECT on the shape it claims, verified by hand before the corpus run
(`/tmp/exp/p7.rb`): `rescue NameError` catches the NoMethodError the nil-receiver
raise produces and prints `undefined method 'each' for nil`; `rescue TypeError`
catches `raise TypeError`; `raise ArgumentError` inside `rescue TypeError` is
re-raised by the guard, so stdout AND the exit status match CRuby (the clause
does NOT over-catch).

The 20 DIFFs are NOT the catch side being wrong. All 20 were classified by
running the built binary and diffing it against the `.expected`, so the
decomposition is measured and not assumed:

| cause | n | witnesses |
|---|---|---|
| Crystal's `Index out of bounds` where Ruby's read answers nil — the parked nil-extension / out-of-range element read, hit BEFORE the clause runs | 9 | `elem_read_past_end_nil`, `ptr_array_nil_elem_read_{begin,case,elsif_ladder}`, `ptr_array_nil_elem_store_{begin,case}`, `boxed_index_elements_passed_strict`, `string_bang_nil_local_raises` |
| Ruby RAISES `NoMethodError` at that site and the emitter calls through instead of raising, so the clause has nothing to catch and the program prints a value — exactly HEAD's documented reason for the refusal | 6 | `module_private_attr_reader` (a private method called), `unreferenced_class_switch_callers` (`allocate` on a module), `class_eval_text_call_before_def_raises` (a class method defined later), `nil_guard_post_test_loop`, `boxed_to_i_nomethod`, `module_function_include_private_copy` |
| raises, but renders Crystal's phrasing (`for an instance of NilClass` where CRuby writes `for nil`) | 1 | `poly_string_transform_foreign_receiver_raises` |
| an unrelated later seam, reached only because the clause no longer refuses | 4 | `poly_step_blockless`, `poly_step_int_and_float` (the parked step VALUE model), `boxed_struct_size`, `str_concat_raise_operand` |

The 66 BUILDFAILs' first Crystal errors are singletons on the programs' next
seams (`undefined method 'v' for Nil (compile-time type is (Sp_Box | Nil))`,
`undefined method 'size' for Nil`, `upto`/`zip` on a union, …) — exposures, not
wrong answers.

## Conclusion

* **H1 and H2 are both REFUTED as a net win**: 8 PASS costs 20 new DIFFs (each
  needing an inventory row) and 66 REFUSED→BUILDFAIL exposures — a far worse
  ratio than the 1–5 exposures a rung normally accepts, and the 20 DIFFs turn
  programs the emitter today refuses HONESTLY into wrong answers. **Reverted**;
  the named refusal stays, and HEAD is unchanged (the manifest and the ledger are
  untouched).
* The claim is now a MEASURED mechanism with a saved patch, waiting on TWO
  rungs, in this order. (1) The out-of-range index read (`a[9]` answers nil):
  it also closes the 8 baselined DIFFs that crash with `Index out of bounds`
  (`array_concat_typed_nil_operand`, `array_nil_bit_after_shift_and_backtrack`,
  `call_plan_target_view`, `hoisted_arg_keeps_nil`,
  `hoisted_store_clears_nil_bit`, `loop_bounded_index_read`,
  `nested_while_shared_header`, `tail_ivar_write_nullable_number`), so it pays
  8 inventory rows on its own. (2) Ruby's `NoMethodError` at the call sites the
  emitter currently calls straight through — a private method reached by name, a
  class method that is not defined yet, `allocate` on a module — a bucket in its
  own right, worth PASSes outside this family. Only then does re-applying the
  patch turn those DIFFs into PASSes instead of new ones. A cheap third, found
  here: the emitter renders `for an instance of NilClass` where CRuby writes
  `for nil`.
* The `&local` proc rung (`## NEXT`'s item 1) is separately blocked on the
  analyzer: an untied proc/lambda literal's parameters come back typed `Int64`
  (`~/.cache/andlocal/tr/u1.rb`, `u2.rb`), so no emitter-only arm can bind them.
