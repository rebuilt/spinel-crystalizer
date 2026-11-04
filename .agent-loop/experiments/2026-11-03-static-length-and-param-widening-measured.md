# 2026-11-03 (22) — two more measured dead ends: `nil_ok` is a CONTEXT fact, and a parameter widening that needs the emitter too (no source change)

## A. Static array length must not decide a nilable read

`test_array_literal_range_past_end` crashes on its first statement
(`x = a[4..]` with `a = [1, 2, 3]`): Ruby answers nil, Crystal's `[]` raises.
The statically-out-of-range rule in the index arm already does this for a
CONSTANT whose value is a literal array (`cr_const_array_len`), so the change
tried was to give a LOCAL whose only write is an array literal (and a direct
literal receiver) the same known length, so a literal index or Range start past
it takes `[]?`.

Measured: it fixes the crash in the target row (the program now runs and closes
its first 17 lines, one trailing line still differing) but it REGRESSES six
programs: four baselined PASSes become BUILDFAIL and two DIFFs become BUILDFAIL
(`test_int_array_array`, `test_issue_3151`,
`test_issue_3227_container_read_mutation`, `test_string_array_insert_element`,
`test_hoisted_arg_keeps_nil`, `test_tail_ivar_write_nullable_number`). The reason
is structural: `[]?` makes the read `T?`, which only a nil-TOLERANT use can
accept, and `nil_ok` is the emitter's (call-site) answer to that question. A
static length is not. The rule stays as it was (constant-ended arrays only).
Reverted; the tree is at HEAD.

## B. Widening a `TY_POLY_ARRAY` parameter's sources is not enough

`test_value_leaves_logic`: the push-evidence pass widens the PARAMETER `q` to
`TY_POLY_ARRAY`; adding "also widen the callers' arguments" there (via
`widen_boxed_local_sources`, the walk the boxed path already uses) compiles but
changes nothing: the emitter leaves a `TY_POLY_ARRAY` parameter UNANNOTATED
(`cr_map_type` has no spelling), so Crystal still monomorphizes `q` from the
call sites, and those still pass a concrete `Array(Int64)`. The rung needs the
parameter annotation (`Array(SpValue)`) as well — a broad change touching every
poly-array parameter — before the source widening can have any effect. Reverted;
the tree is at HEAD.

## Where this leaves the frontier

- `test_array_literal_range_past_end` and the other `Index out of bounds`
  crashes need a nil-FLOW fact (the local's reads are nil-tested), not a static
  length. That is the same missing piece as `test_or_default_never_nil` and
  `test_hash_nil_key_program_last_print`.
- `test_value_leaves_logic` needs the `Array(SpValue)` parameter annotation plus
  the source widening, together.
- Counts unchanged: PASS 1,521 expected / DIFF 53 / BUILDFAIL 307 / REFUSED
  7,276.
