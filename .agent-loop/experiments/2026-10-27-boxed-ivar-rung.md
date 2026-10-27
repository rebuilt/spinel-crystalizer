# 2026-10-27 — the boxed-ivar rung, measured (not landed)

Item: the largest refusal family, "an instance variable with a poly/unknown
type" (756 programs).

## What the code already has

There IS a boxed-ivar path: `CR_POLY_IVARS` (on) declares `@x : SpValue` when
the ivar is poly, the class has NO explicit `initialize` (`!has_init`), and
`cr_ivar_reads_safe` accepts the reads. The 756 refusals are the programs that
fail one of those three conditions.

## Experiment: drop `!has_init`

Relaxing that gate (the read-safety predicate is what guards correctness) moves
**25** programs from REFUSED to emitted. Swept in full:

```
12  REFUSED -> PASS   (array_join_poly_separator, case_when_qualified_class,
                       class_method_self_is_no_escape,
                       const_get_literal_escapes_one_class,
                       exception_nonstring_message_typed, isa_guarded_return_narrow,
                       issue224_bare_new_inherited, ivar_polymorphic,
                       nil_typed_call_equality, poly_gc, user_class_aset_dispatch,
                       void_value_hash_store_nil)
 2  PASS -> REFUSED  (array_new_poly_size, unset_ivar_param_boxes_nil)
 2  REFUSED -> DIFF  (case_when_value_constant, str_array_include_nil_arg)
 8  REFUSED -> BUILDFAIL (bundle_classd_19/46, implicit_alloc_site_holder_*,
                       ivar_recv_before_boxed_index_*, poly_hash_index_dispatch,
                       poly_to_s_base_user_to_s)
```

The 8 build failures are boxed values reaching a concrete operation
(`Float64#*` with an SpValue, an index on a boxed user object, ...): the
read-safety predicate does not see operands, only call receivers. Adding a
blanket "operand of a binary operator" check removed those 8 but then refused
two programs that PASS today (`array_new_poly_size`,
`unset_ivar_param_boxes_nil`), so the predicate must be precise about WHICH
operators accept a boxed operand (`sp_add_any` does; `Float64#*` does not).

## Decision

Not landed: 12 gains do not justify 2 PASS regressions, 2 new DIFFs and 8
honest-refusal→BUILDFAIL conversions. The rung is the right next target, but the
read-safety predicate needs a per-operator table first (and the two PASS
programs are the canaries). Tree reverted; fast gate green; counts unchanged
(952 / 302 / 6,612 expected).

## Second measurement (iteration 123)

Adding the per-operator read-safety table (`+` allowed, every other binop
refuses) did **not** change the transition set at all — the same 12 gains, 2
PASS→REFUSED, 2 REFUSED→DIFF, 8 REFUSED→BUILDFAIL. Excluding Struct classes from
the boxed path did not restore the two canaries either.

Diagnosis from the two canaries: both EMIT (rc=0, PASS) at HEAD, and both are
files with several classes (`test_unset_ivar_param_boxes_nil` has `Deep` with no
`initialize`, whose `@n` already takes the boxed path). Relaxing `!has_init`
makes a DIFFERENT class in the same file take the boxed path, and the refusal
reports that class at the line of the *file's* failure (24 / 37), which hides
which class changed. The next attempt needs a per-class diagnostic (print the
class whose ivar is being decided) to isolate it; the operator table alone is not
the missing piece.
