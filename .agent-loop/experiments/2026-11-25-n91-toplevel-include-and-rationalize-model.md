# Iteration 60 (2026-11-25): frontier re-survey, a landed `include` slice, and `rationalize` measured as needing CRuby's `float_round`

Started at HEAD `e069744cc` (phase n90: 2,261 PASS / DIFF 32 / EXITDIFF 2 /
BUILDFAIL 92 / REFUSED 6,772; manifest 2,387 emitted of 9,159).
Landed: phase n91, the constants-only top-level `include` (+1 PASS).

## 1. A fresh sole-obstacle survey (the state's numbers were inflated)

`SPINEL_CRYSTAL_WHYS=1 bin/spinel --target crystal <prog> -S` for all 9,159
programs (per-program logs `/tmp/exp/inc60/logs`, single-obstacle list
`/tmp/exp/inc60/sole.txt`). **2,141** programs have exactly one distinct obstacle
reason; the previous handoff's numbers had counted multi-obstacle programs too
(`proc` 51 → 39, `include` 11 → 4, `Complex` 29 → 25).

`method 'X' is not in the Crystal subset` (346), named: `proc` 39, `method` 39,
`Complex` 25, `class` 23, `ffi_func` 15, `define_method` 10, `b` 9 (`String#b`),
`lambda` 8, `rationalize` 5, `lazy`/`include`/`eval`/`to_h`/`clone`/`encoding`/
`hash`/`class_eval` 4 each, then 3 each for `bsearch`, `pack`, `caller`, `printf`,
`gsub!`, `Integer`, `pow`, `instance_variable_defined?`, `insert`.
Other single reasons: poly/unknown ivar 172, exception-catch 171 (parked), pattern
matching 79, lambda/proc 79, 64-bit overflow 63, class-body statements 63,
immutable-String `<<` 54, positional keyword hash 53, keyword/rest parameters 38,
poly-receiver yielder 36, non-local multi-assign 29, `Hash.new(default)` 25.

## 2. Landed: a top-level `include` of a constants-only module (+1 PASS)

The handoff proposed emitting a top-level alias per constant. That turns out to be
unnecessary: the analyzer already resolves and spells a path-named module constant
at its full path (`Scale` inside `class Converter` emits
`Units::Metric::Units__Metric__Scale`), so the statement simply has to be consumed.
`cr_toplevel_include_consts_only` (beside `cr_include_decl`) gates on: bare
`include`, one argument that the class table resolves to a program MODULE, no
method scope of that module, the module not reopened later, and every constant the
module's own body writes spelled with `__` (path-named). One statement-loop skip
beside the `include Math` one.

Manifest delta EXACTLY one program, `test_const_toplevel_include_from_bodies`
REFUSED→PASS byte-identical (`1000`, `1000`, `10`). Gate green (agree=132,
refuse=17, diverge=0, inventory 32 rows). 5-program `include` subset: 1 PASS /
4 REFUSED, the refusals being the shapes the gate keeps.

The gate's last condition is not hypothetical — a first version without it also
consumed `test_const_toplevel_include_colliding_leaf`, whose
`Parser::Acceptables::Octal` the analyzer registers under its BARE name: the emitted
file writes `Octal` inside `module Acceptables` and reads `Octal` at the top level,
and `crystal build` answers `undefined constant Octal` (measured). That constant
belongs to the naming model (n729/n746/n858/n863), not to the include. The two
remaining `include` programs need the module's METHODS at the top level, which
Crystal cannot express (no top-level `self`, no top-level `include`; probed at n90).

## 3. `Float#rationalize` (5 sole + 2 `to_r`): the rule is CRuby's `float_round`

Probed CRuby 4.0.9 over 9,968 (value, eps) rows and compared a
"simplest-rational-in-the-interval" model (`/tmp/exp/inc60/model.rb`).
The model reproduces most of the surface:

- `2.5.rationalize(0.75)` → `(2/1)`, `5.0.rationalize(1.0)` → `(4/1)`,
  `5.0.rationalize(10)` → `(-5/1)`, `0.75.rationalize(2)` → `(-1/1)`,
  `1.5.rationalize(2)` → `(0/1)`, `-2.7.rationalize(2)` → `(-1/1)` — i.e. smallest
  denominator, then smallest numerator, computed on `|v|` and negated for a
  negative receiver, over the CLOSED interval;
- eps `0.0` → the exact binary ratio; `0.0`/`-0.0` → `(0/1)`; `Infinity`/`NaN` →
  `FloatDomainError`; a non-numeric eps → `NoMethodError: undefined method 'abs'`.

It mismatches 2,459 rows for three structural reasons:

1. **below the float's ulp** CRuby answers the exact binary ratio of `v`
   (`7.225663103256525.rationalize(1e-300)` →
   `8135373414832707/1125899906842624`), because the interval degenerates;
2. the interval bounds are computed in **Float**, not exact rationals
   (`7.225663103256525.rationalize(1e30)` → `-1000000000000000019884624838656`,
   the FLOAT value of −1e30, while the exact-rational bound ends …648);
3. for a very small **relative** eps the answer is not the minimum-denominator
   rational in the interval: `-0.011749917444006996.rationalize()` →
   `-32127002/2734232147`, though `-2070995/176256132` lies inside with a smaller
   denominator.

Conclusion: the honest rung is a transcription of CRuby's `float_round`
(plus `float_to_r` for the eps-0 and below-ulp arms), not a heuristic; anything
else puts wrong Rationals into seven programs.

## 4. Disproved: a subjectless `case` re-evaluating a later arm's condition

The hypothesis that `case` / `when false` / `when !obj.body` evaluates the method
twice (a "guard decided from the first arm only" bug) was tested with a minimal
program at HEAD and again after this commit: CRuby prints `body` once and the built
program prints `body` once — byte-identical. No such bug; the note previously filed
here (and its invented function names, which do not exist in the file) is retracted.

## 5. Read-only facts worth keeping

- `SpFrz.key` (src/codegen_crystal.c ~53895) keys a `Reference` by `object_id` and
  everything else by `hash`, so a plain immutable String's frozen bit would be
  content-keyed. Harmless while mutability is SpStr-only (SpStr is a class, so it
  keys by identity); worth remembering before freezing a plain String.
- `bin/spinel --target crystal prog.rb -S` emits NOTHING for a refused program
  (`--defer-refusals` produces no Crystal output either), so a refused program's
  emitted shape can only be probed by editing a copy.
