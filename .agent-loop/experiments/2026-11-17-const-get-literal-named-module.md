# const_get(:LITERAL) on a named program module -- the naming rung

Date: 2026-11-17 (driver iteration 4, item (n2)).

## Survey

`test/{compact_path,nested,const}_*.rb` = 128 programs.  A full subset run
(`scripts/crystal_corpus.sh`, 8 jobs) reads PASS 30 / DIFF 1 / BUILDFAIL 1 /
REFUSED 96.  First-refusal clusters:

| count | reason |
|---|---|
| 12 | exception class 'NameError' has no Crystal equivalent (PARKED: 176) |
| 7 | a side-effecting statement in a class/module body |
| 6 (+2 `__const_get__`) | method 'const_get' is not available on this receiver |
| 5 | Struct factory `new` (class-value model, PARKED) |
| 5 | instance variable with a poly/unknown type (PARKED: 164) |
| 4 | `::` constant read on a runtime value (class-value model) |
| 8 | ConstantPath/Operator/Or/And write nodes |
| 3 | pattern matching |

Corpus-wide census over `20261117-054040/logs` confirms the same ordering:
`const_get` = 7 sole-first-refusal programs (+2 analyzer-synthesized
`__const_get__`), constant WRITE nodes = 19, `class << obj` family inside a
class body = 15 deep marks, and everything else in the naming space lands on the
parked class-value / exception-catch models.

## Candidates measured and rejected

* **Constant-path WRITE (`M::X = v`)** -- `test_bare_const_alias_reopen`'s
  `PolygonAlias::EDGES = 5` hand-simulated as `class Shapes::Polygon; EDGES = 5;
  end`: emits, but the FIRST half of the same program already mis-emits
  `class PolygonAlias` as a top-level `class Polygon` (undefined method
  `corners`), so the write rung alone cannot pass it.
  `test_root_scoped_constant_in_method`'s `::ROOTED = 7` folds to the existing
  `ROOTED = 7_i64` cleanly, but the same program's `::Integer.sqrt(17)` emits
  `Int.sqrt`, a build error -- REFUSED->BUILDFAIL only.
* **`__spinel_cg_*` (analyzer `const_get`-on-self lowering)** -- all six
  programs carry a further named seam on the same stub (`rescue NameError`,
  `class << obj`, `private_constant`), so emission support buys 0 PASS.
* **Struct factory constant (`S = Struct.new(...)` under a namespace)** --
  5 programs, needs the parked class-VALUE model.

## Chosen rung and its proof

`M.const_get(:X)` / `M.const_get("X")` where `M` is a program module/class (or
`Object`) and the name is a literal: the constant is statically known, so emit
its current spelling (`M::X`, or the nested class's emitted path).  A literal
name the module (and its ancestors and Object) does not define raises Ruby's
NameError with Ruby's exact text ("uninitialized constant M::Missing", "wrong
constant name lower", and no receiver prefix for Object).

Discriminating experiment: hand-simulate `test/const_get_literal.rb` with each
call replaced by the fold's answer (`/tmp/exp/rootwrite/sim1.rb`) -- emits
(unsupported=0), builds, and `diff -u ref.out got.out` is EMPTY.  The same
simulation of `test_const_get_class_name.rb` needs a `rescue NameError` clause,
which is the parked catch mapping, so that program is NOT expected to move.

Expected gain: exactly `test_const_get_literal` REFUSED->PASS unless the
implementation's resolver reaches more.
