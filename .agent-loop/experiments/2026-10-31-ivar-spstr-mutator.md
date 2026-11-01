# 2026-10-31 — instance-variable SpStr mutators dispatch at run time (4 PASS)

## Hypothesis

Iteration 400's six scan exposures include
`test_scan_ivar_subject_mutated_in_block`, whose first error is
`undefined method 'concat' for String (compile-time type is (SpStr | String))`:
`@s = +"abc"` makes the ivar declaration `@s : String | SpStr`, but the mutator
arm only consulted the LOCAL SpStr sets, so `@s.concat("z")` was emitted raw and
String has no `concat`. `cr_ivar_is_spstr` already exists (it spells the
declaration) but no mutator path used it. Teaching `cr_read_may_spstr` about an
ivar read should route `<<`, `concat`, `[ ]=` and the bang mutators through the
existing `sp_mut_*` runtime dispatch.

## Command

```sh
bash scripts/crystal_corpus.sh <changed-manifest list> /tmp/opencode/changedN 4
```

## Result

Manifest delta: 7 programs.

- `test_scan_ivar_subject_mutated_in_block` BUILDFAIL→**PASS** (the target).
- `test_issue_3227_cross_method` REFUSED→**PASS**.
- `test_scan_ivar_subject_method_in_block` REFUSED→**PASS**.
- `test_share_strings_rule_locals` REFUSED→**PASS**.
- `test_ivar_nil_guard_reads_slot_not_hold` and
  `test_scan_param_subject_implicit_calls` REFUSED→BUILDFAIL exposures (the
  receiver now translates; each stops on a distinct downstream shape).
- `test_ordered_string_recv_byte_face_writeback` stays BUILDFAIL (emission
  changed, status did not).

No baselined PASS changed status.

## The exposure the first cut created

Without the second piece the rung turned `test_ptr_array_push_poly_local`
REFUSED→**DIFF**: `@s << x` in `Text#add` now translates, and the program then
reaches `unless Text === t` where `t = @buffer[-1]` is an element of a pinned
`Array(SpValue)`. The `===` arm emitted `t.is_a?(Text)` on the SpValue wrapper,
which is always false, so each text call pushed a new Text (`B T(a) T(b) …`
instead of `B T(ab) …`). Measured CRuby output in the experiment.

The fix is an honest refusal, not a placeholder: `cr_local_binds_boxed_elem`
recognises a local whose write is an index read of a pinned boxed array
(`poly_arrays` for a local or ivar), and the `===` arm names the construct
("a class test on a boxed container element; the SpValue box carries no
run-time class test yet"). The program returns to REFUSED, so the rung lands no
new DIFF. The guard is `!cr_node_is_spvalue(...)` so an operand the emitter
already recognises as boxed keeps its old path untouched; the manifest delta
stayed at the same 7 programs, all non-PASS at baseline.

## Conclusion

Land it. Expected at HEAD: **PASS 1,333**, BUILDFAIL 356, REFUSED 7,363. The
boxed class test itself is the next step for `test_ptr_array_push_poly_local`
(`sp_boxed_is?` plus element-boxed-local tracking); the two REFUSED→BUILDFAIL
exposures are one-program rungs.
