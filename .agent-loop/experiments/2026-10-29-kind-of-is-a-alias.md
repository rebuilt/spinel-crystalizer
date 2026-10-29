# 2026-10-29 — `kind_of?`/`fail`/`one?` + the `is_a?` constant folds (+6 PASS)

## Selection

The per-name sole-obstacle histogram still had a cluster of small
alias/predicate names. This iteration took the ones whose Crystal spelling is
*exactly* Ruby's, and the fold that `kind_of?` exposed:

- `kind_of?` → `is_a?` (Ruby's two names are one method)
- `fail` → `raise` (Kernel#fail is Kernel#raise under another name)
- `one?` (Crystal has it; the blockless form uses the same truthiness)
- `Hash#merge` with no argument (Ruby answers a copy; Crystal's merge requires
  an argument)
- and two named refusals where the emitted Crystal was a guaranteed build
  error: `Hash#slice` (no Crystal form) and `chr` on a receiver whose class is
  not statically known (Integer#chr and String#chr are different forms).

## The `is_a?` constant folds that `kind_of?` exposed

Adding `kind_of?` (via `isa_const` + a name translation) immediately DIFFed
`test_bool_is_a_true_false`, which uses `true.is_a?(FalseClass)` — the old
`cr_core_class_name` maps both TrueClass and FalseClass to `Bool`, so both
answered true. The same fold fixes pre-existing `is_a?` bugs:

- `Object`/`BasicObject` → `true` (everything is an Object in Ruby; Crystal's
  value types are not `Object`s, so `5.is_a?(Object)` answered false),
- `TrueClass` → `x == true`, `FalseClass` → `x == false` (Crystal has one Bool),
- `Numeric` → Crystal's `Number` (Crystal has no `Numeric`; `is_a?(Numeric)`
  was a build error).

A DIFF on the ledger, `test_poly_is_a`, turned **PASS** from these folds.

## Measured

Family subset (all 212 programs mentioning `fail`, `one?`, `kind_of?`):
**+5 PASS** (`test_array_predicate_no_block`, `test_bool_is_a_true_false`,
`test_fail_diverges_like_raise`, `test_is_a_toplevel_scoped_const`,
`test_kernel_fail_alias`), and no status lost.

Wide subset (all 816 programs mentioning `is_a?`/`instance_of?`/`kind_of?`/
`.chr`/`slice`/`.merge`/`.one?`): 3 REFUSED→PASS and **DIFF→PASS
`test_poly_is_a`**, 0 PASS lost, 0 new DIFF, 0 status changes in the other
direction. The manifest delta is 5 NEW-EMIT + 3 CHANGED (`test_poly_is_a` and
two is_a? programs whose answer is unchanged but whose emitted code is the
fold).

`fail` needed a guard: a user-defined `def fail(score)` must keep its name, so
the normalisation runs only when `cr_user_method_ok` says the call is not a
user method (`test_fail_diverges_like_raise` defines exactly that and passed
after the guard).

## Measured and dropped: `String#getbyte`

The same histogram showed `getbyte` (2 programs). Crystal's `byte_at?` matches
Ruby's `getbyte` (negative index, nil past either end), so a small widening
helper was implemented. It bought no PASS — both programs stop on unrelated
gaps (`(Int64 | String)#chr` and an `Array(Int32)`/`Array(Int64)` element
mismatch) and became REFUSED→BUILDFAIL — so the arm and helper were reverted.
The `chr`-on-poly refusal stays: it converts that program's next obstacle from
a build error into a named refusal.

Expected adopted-relative: **PASS 1,068**, DIFF 70, BUILDFAIL 319, REFUSED
6,484. `test_poly_is_a`'s inventory row will go stale at the next re-baseline
(the run that adopts it must remove the row).
