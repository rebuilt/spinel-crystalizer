# 2026-12-05 — `super` with no grandparent: the census, and the `freeze` rung (n290)

## Hypothesis

The 13 sole-obstacle programs refused with

    a `super` in a class whose superclass has no superclass

refuse because Ruby's `Object` answers the name while Crystal's `Reference`
does not. If the names split into a few implementable ones, the rung is the
few, not the thirteen.

## Census (measured, not reasoned)

Built a temporary variant that emits the verbatim `super` at that refusal
(`if (getenv("SPINEL_SUPER_ANY")) return 1;`, reverted), emitted all 13, and
read the enclosing `def` of every `super` in the emitted `.cr`:

| program | `super` sits in | Ruby reaches | this rung? |
|---|---|---|---|
| super_freeze_object | `def freeze()` | Object#freeze | **yes** |
| cls_fact_super_builtin_answers_self | `def freeze()` | Object#freeze | **yes** |
| exception_message_override | `def initialize(n : Int64)` | Exception#initialize, under a `message` override | no (the n510 divergence guard) |
| base_exception_message_under_nonstring_override | `def initialize(code : Int64)` | idem | no |
| gc_fresh_receiver_eq_exc_rooted | `def initialize()` | idem, under a `to_s` override | no |
| exception_reopen_initialize | `def initialize(msg = "no key", *, receiver, key)` | a REOPENED builtin exception's parent | no |
| poly_new_struct_arm | `def initialize(a : Int64)` | the Struct's generated initialize | no |
| builtin_module_singleton_prepend | `def _fork()` (module prepended to `::Math.singleton_class`) | a builtin singleton chain | no |
| class_inherited_extend_struct | `def inherited(sub)` (cmethod, module) | Class#inherited through an extend | no |
| class_method_super_keeps_receiver | `def who()` / `def self.label()` (modules) | Ruby raises NoMethodError; `cr_super_via_module` cannot prove it | no |
| respond_to_missing_builtin_probe | `def respond_to_missing?` inside `class Object` | BasicObject (unmodelled) | no |
| singleton_class_prepend_in_body | `def const_missing(name)` (private, module) | a builtin singleton chain | no |
| respond_to_builtin_literal_beside_override | `def respond_to?(name, include_all = false)` | Object#respond_to?'s builtin surface | no (the n41–43 census, per-name) |

So the handoff's `initialize ×6` came from the 20 logs that mention the why;
the 13 SOLE-obstacle ones are 2 `freeze`, 4 exception `initialize`, and 7 each
in a different area. The bounded rung is `freeze`.

## Probes against live CRuby 4.0.9

* `class B; def initialize; super; end; end; B.new` — legal, answers the object.
  Already handled: `cr_super_builtin_parent` accepts `initialize` at `fwd == 0`.
* a bare `super` from `def initialize(x)` — `ArgumentError: wrong number of
  arguments (given 1, expected 0)`; the existing arm refuses it (`fwd != 0`).
* `super` from `freeze` — freezes the receiver and ANSWERS it:
  `[c.freeze.equal?(c), c.frozen?]` is `[true, true]`.

## Hand-patch experiment (the discriminating one)

`test/super_freeze_object` emitted with the temporary switch, its `super`
replaced by the n916 frozen model's own spelling `SpFrz.freeze(self)`:

    crystal build -o sfo.bin sfo.cr && ./sfo.bin    # → [true, true, true]
    ruby test/super_freeze_object.rb               # → [true, true, true]   IDENTICAL

Same for `test/cls_fact_super_builtin_answers_self` (`other` / `box`):
**IDENTICAL**. `SpFrz.freeze(o : T) : T forall T` records the identity and
answers the receiver, which is exactly Ruby's `Object#freeze`.

## Guards that are load-bearing (each one probed)

* `self->parent < 0` — with a WRITTEN parent (`class B < A`, `A#freeze`) Ruby
  calls the parent; probe `p2` keeps the pre-existing ancestor path and agrees.
* `!comp_class_is_module` — a MODULE's `super` resolves at inclusion time, not
  against Object. **This guard caught a real mistake**: the first version passed
  `g` instead of `g->c`, the build failed, and the stale binary emitted
  `SpFrz.freeze(self)` inside `module M` (probe `p1`). `make`'s status was lost
  behind a `grep` in the pipeline — check the binary's mtime, not the pipeline's.
* `!is_struct && !is_data` — those are Crystal VALUE types: the registry keys a
  non-Reference by `hash` and the call would answer a COPY where Ruby answers
  the receiver. Probe `p4` (a Struct block's `def freeze`) stays refused.
* `fwd == 0` — `def freeze(x = nil); super; end` forwards one argument, which
  Ruby answers `ArgumentError`; probe `p3` stays refused.
* `cr_exception_superclass(g, self) == NULL` — an exception class's `frozen?`
  read is not the registry's, so freezing there could answer `true` where the
  read says false.
* `g->has_freeze_call` — that flag is the condition that EMITS `SpFrz`; a
  `def freeze` sets it (`cr_scan_freeze_facts` counts `NK_DefNode`), so the
  spelling always has its module.
* `!cr_chain_has_def_after(g, g->cur_class, "freeze")` — an included module or
  ancestor that defines `freeze` is who Ruby really calls; `cr_anc_after` also
  answers -1 (→ refused) for a `prepend` or a chain too deep to order.

## Not taken

`respond_to?` is the only other name with a corpus program, and answering
`super` there means the whole builtin `respond_to?` census for a user object
with a COMPUTED name (n41–43 built that fold for a LITERAL name only, with a
measured completeness whitelist). One program for a name-keyed whitelist is the
wrong risk; it stays refused.

`p5` (`Box.new.freeze.class` → `Sp_Box`, Ruby `Box`) is a PRE-EXISTING gap, not
this rung's: `p Box.new.class` answers `Sp_Box` at HEAD with no `super` and no
`freeze` anywhere in the program (probe `p6`). It belongs to the class-value /
`method 'class'` bucket.

## Result

2 REFUSED→PASS (`test_super_freeze_object`,
`test_cls_fact_super_builtin_answers_self`), measured again at the landing commit:
each is PASS in the corpus harness, and the manifest delta is exactly those two
NEW-EMIT rows (**2,856 → 2,858** emitted of 9,159 — the 2,855/2,857 the handoff
carried was one row low), so no baselined verdict can move. The other 11 keep
their named refusal (re-checked at this HEAD: `exception_message_override`,
`poly_new_struct_arm`, `respond_to_builtin_literal_beside_override` and
`singleton_class_prepend_in_body` still refuse with the same why). Full gate green.
