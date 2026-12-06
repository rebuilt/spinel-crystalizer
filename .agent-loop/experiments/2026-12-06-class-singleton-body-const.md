# 2026-12-06 — `class << <Constant>` as a class-body statement (n292)

Follows `2026-12-06-class-singleton-top-level-self.md` (n291), which closed the
top-level `class << self` bucket and left the 15-program `class << obj`
sole-obstacle bucket as the class-singleton rung. This note covers the one
slice of that bucket the emitter can reach today: `class << Const`, where the
constant names a program-declared class or module, written as a statement in
another type's body.

## Hypothesis

`class << Ext` reopens the singleton class of `Ext`. Ruby runs its body where
the statement stands, and every plain `def m` (or `def self.m`) inside it is a
class method of `Ext`. The analyzer already attaches those defs to `Ext` as
cmethods (the same table entry a top-level `def Ext.m` gets, which n749/n752
emit through a type reopening), so the emitter needs one new arm: emit the
body inside an ABSOLUTE reopening of `Ext` at the statement's own position.

## Census (from the n291 run's `SPINEL_CRYSTAL_WHYS=1` re-emission)

| program | shape | verdict here |
| --- | --- | --- |
| `class_body_singleton_class_of_const` | `class << Ext` in `class Host`'s body, a `puts` + `def helper` | **in scope** (target) |
| `singleton_class_block` | three top-level `class << Greeter/Calc/Registry` | next seam: `Registry`'s defs read the class-level `@items` |
| `singleton_class_body_constants` | `class << self` body with `TABLE = {}` | different slice (`class << self` body constants) |
| `singleton_class_visibility_def` | `private def self.pz` | refused today as method `private`, unchanged |
| `module_singleton_accessor`, `..._poly` | `.singleton_class` accessors | needs the parked class-VALUE model |

The target's refusal is at the statement: `spinel: test/class_body_singleton_class_of_const.rb:8: `class << obj``.
Tracing where that statement goes: the class-body walk in `cr_emit_class`
records any unhandled body statement (`src/codegen_crystal.c:69449` — the
"any other statement" arm), and Pass 2 re-emits it at the class statement's
position with `cr_emit_stmt` (`:71268`), whose default routes to `cr_emit_expr`
and refuses by node kind (`:23770`). So the fix belongs in the Pass-2 consumer,
not in `cr_emit_stmt` itself (that function is ~1,930 lines and must not grow).

## Probes

`crystal build --release`, Crystal 1.21:

* `t.cr` — a top-level `module Ext; end` followed by a separate
  `module Ext; def self.helper; :helped; end; end` builds; `p Ext.helper`
  answers `:helped`. A reopening of a module adds the class method.
* `t2.cr` — the shape the emitter will produce for the target: an ABSOLUTE
  reopen nested inside the Pass-2 reopening of the *host* class

  ```crystal
  module Ext
  end
  class Host
  end
  class Host
    puts "before"
    module ::Ext
      puts "in Ext's singleton class"
      def self.helper
        :helped
      end
    end
    puts "after"
  end
  p Ext.helper
  ```

  builds and prints exactly CRuby's order — `before`, `in Ext's singleton
  class`, `after`, `:helped`. So (a) an absolute reopen may nest inside another
  type body, (b) a statement inside it runs at that position (Crystal does not
  hoist the statements of a *second* reopening), and (c) `def self.m` written
  in the reopen is visible to a call site that spells `Ext.m`.
* Crystal rejects `class <Name>` when the name was declared `struct` (a
  reopened builtin, and a `Struct.new` class emitted as `struct`), so the arm
  excludes those spellings and keeps the named refusal.

## Conclusion

Land `cr_emit_sclass_const`, hooked at the Pass-2 class-body consumer only:

* receiver is a bare `ConstantReadNode` that `comp_class_index` resolves to a
  program class or module (a builtin reopen, a Struct/Data and a core-reopen
  name keep the refusal);
* the body is 1..64 statements, each either a plain `def` whose scope is a
  cmethod of that very class, or a bare `puts`/`print`/`p` call (no receiver,
  no block) — the statement that runs. A def body that reads an instance
  variable is refused (Ruby's class-level ivar has no slot in the emitted
  reopening: `singleton_class_block`'s `@items`);
* the statement emits flush-left, the way the `def (OtherKlass).m` reopening
  (`:69272`) and every other type declaration already do.

Everything else keeps the named `class << obj` refusal unchanged.

## Re-verification (the commit turn)

The session that wrote the change died before committing, so every claim above was re-measured:

* clean `make -j` build, binary mtime checked; the emitted `.cr` builds `--release`; its stdout is
  byte-identical to live CRuby 4.0.9 and to the pinned `.expected`.
* `comm` of the old and new sorted emission manifests: the ONLY added line is
  `test_class_body_singleton_class_of_const` and the ONLY removed line is its `-` (refused) row —
  2,859 emitted of 9,159. No other program's `.cr` changed, so no baselined verdict can move.
* the 171 programs that mention `class <<` (171 paths fed to `scripts/crystal_corpus.sh`, which
  wants `test/x.rb` paths, not bare names — bare names silently report every program REFUSED):
  PASS 11 / DIFF 1 / REFUSED 159, and exactly two rows moved, both REFUSED→PASS.
* one of those two is NOT this rung's: reverting the emitter change and rebuilding (emission-only
  revert, so the binary really is HEAD's) shows `test_main_singleton_class_self_beside_object_method`
  already emits at HEAD — it is n291's gain, whose baseline row predates it. **This rung's own gain
  is 1.**
* the ivar guard is real: `cr_node_has_kind`'s 4th argument is the STARTING depth (it stops at 48),
  so the call passes 0 for the full walk; a hand-written `class << Reg; def self.count; @items.size;
  end; end` neighbour still refuses with `class << obj` (and its poly-ivar form refuses earlier).
* side measurement for the NEXT item: Crystal 1.21 parses `arr.map do |q| q end[0]` with the postfix
  on the CALL (`b1.cr` answers `String`, as `b2.cr`'s parenthesized form does), so iteration 231's
  `end[...]` refusal is not a parse limit; `arr.each do |q| q end[0]` dies `undefined method '[]'
  for Nil` because Crystal's `Array#each` answers Nil where Ruby answers the receiver.
