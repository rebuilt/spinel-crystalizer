# 2026-11-02 — iteration 30 frontier audit: every remaining item is parked

Iteration 517. After the adoption of run `20261102-161018` (1,464 PASS / DIFF 88 /
BUILDFAIL 319 / REFUSED 7,286) the frontier was audited against the repo's own
tools. Every actionable item left needs a representation rung, an analyzer change,
or an unconditional runtime edit with a full loop-owned run, so none was landed
this turn.

## Audit

- `scripts/crystal_obstacle_survey.sh`: the large `only` buckets are all parked —
  the method-name long tail (531, headed by `proc`/`method`/`class` = Proc/lambda,
  class objects, Rational), the exception-class bucket (176), class-body
  statements (164, parked at iteration 515 with its measured 5 PASS / 1 BUILDFAIL /
  3 DIFF split), poly/unknown ivars (149), the immutable-String `<<` family (91,
  needing the mutability model), lambda/proc (83), pattern matching (71), 64-bit
  overflow (57).
- `scripts/crystal_buildfail_survey.sh`-style sampling of the 319 BUILDFAILs:
  the recurring first errors are the boxed-hash/array store mismatches
  (`sp_store_any`, `Hash(...)#[]=` with a foreign key/value), `undefined method
  '[]?' for Nil`, `undefined method 'n' for SpValue` — all the same parked
  poly/boxed-container model.
- The DIFF inventory (88 rows): the families are method-version (12), regexp (9),
  enumerator-values (5), poly-container (4), fs-engine (4), core-semantics (4),
  string-faces (3), random (3), nil-extension (3), class-display-name (3),
  blockless-enumerator-value (3), analysis-hoisting (3) — each needs a model, not
  a typo. Newly measured this turn: the three `class-display-name` rows all come
  from a BUILTIN class used as a VALUE (`Integer` prints `Int`, `Array` prints
  `Array(T)`, a module prints `Class`), i.e. the class-object surface, parked in
  BLOCKERS.md with its unblock.
- Already-parked items with their unblocks: the union-member list (`map`/`each`
  on a union, and the older `sub`/`split` row), the nil-extension rung
  (`Array#insert`, `array_gap_is_nil`, `test_int_elem_operand_order`,
  `test_loop_bounded_index_read`, the M2 `fixable` row), the masgn index-store
  lowering (an analyzer question needing `make test`), the class-body two-phase
  emission, `Exception#detailed_message` (needs the per-name exception class),
  and the five iteration-510 exposures.

## Result

No source change; the tree is at the adopted HEAD and the gate is green. Counts
stand: **PASS 1,464**, DIFF **88**, EXITDIFF 2, BUILDFAIL **319**, REFUSED
**7,286**.
