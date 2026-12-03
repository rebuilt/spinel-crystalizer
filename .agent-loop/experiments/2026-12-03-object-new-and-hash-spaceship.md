# 2026-12-03 — `Object.new` / `BasicObject.new` and `Hash#<=>`

## Frontier measurement (iteration 31)

Rebuilt the sole-obstacle histogram from a fresh `SPINEL_CRYSTAL_WHYS=1` emit
over all 9,159 programs (logs kept in `/tmp/obst31`):

```
455  method 'X' is not in the Crystal subset          (long tail; see below)
205  the exception class 'X' has no Crystal equivalent to catch   [parked]
169  an instance variable with a poly/unknown type                 [parked]
 80  pattern matching (`case ... in ...`)
 80  a lambda/proc                                                 [parked]
 65  an integer that overflows 64 bits                             [parked]
 62  String `<<` on an immutable String                            [parked: handle model]
...
 10  method 'new' ... (Crystal's Object is not instantiable with new)
```

### Pattern matching, sized

The 80 sole-obstacle programs were read. They are dominated by ARRAY and HASH
patterns: `in [a, b]`, `in {k: v}`, find patterns `in [*h, x, *t]`, pins `^x`
and guards. A bounded scalar slice (literal / class / nil / range / regexp with
no binding) reaches only `format_held_case_in`, `branch_empty_literal`,
`case_in_empty_arm_value` and `case_in_bool_class`-shaped arms — about 3–4
programs for a new `CaseMatchNode` emitter arm plus per-pattern `===` rules and
nilable binding declarations. The bulk (deconstruct / deconstruct_keys / find /
pin / guard) needs the match-value model. Not the best next rung; recorded.

### Chosen rung: `Object.new` (10 sole-obstacle programs)

The refusal was gated to a program that REOPENS `Object`; a plain `Object.new`
was named with the measured reason "Crystal's Reference#to_s/<=>/singleton
rendering where Ruby answers Object's". That reason is exactly what this rung
supplies:

* `Object.new` emits `SpRbObject.new()` unconditionally; `BasicObject.new`
  emits `SpRbBasicObject.new()` (its Ruby class name, `sp_ruby_class_name`
  reads `cls.name`).
* The prelude gives SpRbObject Ruby's `#<Object:0x...>` `to_s`/`inspect` and
  `Object#<=>` (`0` for the same object, `nil` otherwise) — each emitted only
  when the program does not itself define that method on Object/Kernel
  (`cr_object_surface_named`), so a reopened `to_s` is never shadowed.
* Ruby's `Hash#<=>` is Object#`<=>`: a static arm emits
  `((h) == (other) ? 0 : nil)` for a hash receiver (Crystal's Hash has no `<=>`
  at all). `test_hash_spaceship_equal` also compares two hashes read from a
  mixed literal, so the cmp_any helper gained a Reference arm (`return 0 if
  x == y`, gated on `uses_object_new` so no other program's comparator moves).
* `sp_box(v : SpRbObject)` (gated) so a boxed carrier can hold one.

## Measurement

14 changed programs (the 10 `Object.new` programs + the 4 already-PASS programs
whose emission moved: `user_eq_hash_operand`, `kernel_reopen_public_receiver`,
`ivar_reflection_object_wide`, `object_method_poly_receiver`), corpus harness:

```
PASS        9
DIFF        1   test_ruby_engine_guarded_return
BUILDFAIL   4   test_user_eq_hash_operand (was BUILDFAIL), + 3 exposures
```

Gains (all REFUSED→PASS, byte-identical to CRuby): `test_basicobject_new`,
`test_object_dup_copies`, `test_object_new_sentinel`,
`test_poly_object_default_render`, `test_issue_3017`, `test_hash_spaceship_equal`.

Exposures (REFUSED→BUILDFAIL, each at its program's next unrelated seam):
`test_fetch_block_ends_in_return` (return from a captured fetch block),
`test_safe_nav_poly_dispatch` (safe-nav poly dispatch), and
`test_poly_arm_keyword_hash_beside_default_root` (a `match` on a poly union).

`test_ruby_engine_guarded_return` becomes a DIFF because it branches on
`RUBY_ENGINE`: the emitted program answers `"spinel"` (as the C backend does)
while the corpus oracle is CRuby (`"ruby"`). Same family as the already
inventoried `test_ruby_engine_dead_branch` → `fs-engine` / `environmental`.
