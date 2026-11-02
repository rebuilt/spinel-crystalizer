# 2026-11-02 — a comparator overload for a reopened `Integer` (no PASS move)

Iteration 497. Frontier: the `<=>` exposures left by iteration 496. Each was
probed; the one that landed is a correctness fix in the comparator-overload
emission, with no status change.

## Landed: `sp_cmp_user` for a user class named `Integer`

`test_boxed_reopened_spaceship` reopens `class Integer` (so its `<=>` answers 7
for every operand). The class DECLARATION is emitted as `struct Int` (the
existing native-reopen rule), but the comparator overload the `sp_cmp_any`
machinery emits for a class defining `<=>` was spelled from the Ruby name:
`def sp_cmp_user(x : Integer, y : Integer)`, which Crystal rejects
(`undefined constant Integer`). The overload now maps `Integer` to Crystal's
native `Int`, the same spelling the declaration uses.

That removes the build error; the program still stops on its NEXT seam
(`int_or_nil <=> Co.new`, a NILABLE Integer receiver), so no status moves.

## Measured and NOT landed: extending `<=>` to a nilable receiver

Making the iteration-496 `sp_cmp_nil_any` arm fire for a nilable LOCAL
(`Int64?`) as well as a nil/boxed operand made `test_boxed_reopened_spaceship`
build — and then DIFF: the program's own `Integer#<=>` must answer 7 for
`int_or_nil <=> Co.new`, while the helper's generic path raises and answers nil.
Guarding on `cr_user_method_ok(g, "<=>", <receiver kind>, 1)` did not recover it
(the receiver's kind there is the nilable integer, not the class the reopen
targets), so a faithful spelling needs a nil-tolerant dispatch that calls the
program's method on the non-nil arm — a rung of its own. Reverted; the nilable
receiver keeps the refusal and the program keeps its BUILDFAIL.

## The other two exposures, measured

- `test_string_cmp_object_operand` needs CRuby's `rb_invcmp` protocol: a
  `String#<=>` with a non-String operand asks the OPERAND to compare itself and
  negates the answer (nil when the operand's class has no `<=>` or answers nil),
  plus the `to_str` coercion and the non-Integer-answer normalisation. One rung,
  not a typo.
- `test_time_cmp_nilable_operand` needs `sp_box(Time)`: the ordered compare is
  emitted on two BOXED values, so the SpValue `Raw` union would need a Time arm —
  an UNCONDITIONAL runtime edit, which needs a full loop-owned run to validate.

## Result

Manifest delta is exactly one program (`test_boxed_reopened_spaceship`, still
BUILDFAIL at its next seam). No PASS change, no DIFF, no regression.

Gate green (`JOBS=12`, manifest regenerated with that one row, DIFF inventory
unchanged, ledger agree=107 refuse=19 diverge=2).

Expected at HEAD: unchanged — **PASS 1,446**, DIFF **90**, BUILDFAIL **319**,
REFUSED **7,302**.
