# `class << obj; def m; ...; end; end` — the block form of `def obj.m`

Item (iteration 16, phase n159): the handoff's `class << obj` sole-obstacle
bucket. The bucket key is `cr_kind_why`'s generic name for EVERY
`NK_SingletonClassNode` refusal, so the census bucket is not literally
"local receiver": of the 171 corpus programs mentioning `class <<`, only
`test/singleton_class_object.rb` refuses SOLELY on it with a non-self
receiver (constant and local), and the other sole-obstacle members are
`class << self` bodies of `attr_*`/visibility/conditional defs (a different,
parked family).

## Hypothesis

The analyzer already models the shape. `register_singleton_defs`
(src/analyze_scope.c:3175) lists `NK_SingletonClassNode` explicitly —
"`class << obj; def m; ...; end; end` -- the block form of def obj.m" — and,
for a receiver traced to one `new`, synthesizes/uses the object's
`<Host>__sg_N` subclass, then reattaches every `DefNode` in the body to it
(`is_cmethod = 0`, `class_id = newci`). So the defs are ordinary methods of
a class the emitter ALREADY declares and emits methods for (Pass 2's
`def (obj).m` arm at src/codegen_crystal.c:58648). The only missing piece is
the statement: the emitter's program-statement walk has no
`NK_SingletonClassNode` arm, so the node falls through to
`cr_emit_stmt` -> `cr_emit_expr` -> "`class << obj`" refusal.

## Probe

    o = Object.new
    class << o
      def m
        1
      end
    end
    p o.m

CRuby: `1`. Crystal target at HEAD:
`spinel: p.rb:2: `class << obj` (1 total outside the subset)`.

`--dump-ast` shows the body def is a child of the SingletonClassNode. The C
backend compiles it (`bin/spinel p.rb -o p.bin` -> `1`) and its emitted C
names the synthesized class `sp_Object__sg_base__sg_2` with the method
`sp_Object__sg_base__sg_2_m` — i.e. the analyzer attached the def to the
synthesized class, exactly as predicted.

Control: the equivalent `def o.m; 1; end` program ALREADY compiles under
`--target crystal`; its emitted `.cr` declares
`class Object__sg_base__sg_2 < Object__sg_base` (the Pass-1 synthesized-class
loop) and emits the method at the STATEMENT's position through the same
`cr_emit_method` in a `class Object__sg_base__sg_2 ... end` reopening.

## Conclusion

The arm is a statement-position emission, not a new model: for a
`class << <expr>` whose body is one or more receiverless `def`s whose scopes
the analyzer attached to a `__sg_` class, emit each def wrapped in its
class's reopening and consume the node. Everything else (an `attr_*` macro,
a visibility call, a constant, a conditional def, a receiver with no
synthesized singleton class) keeps the named refusal.

Measured hazard to check: `super` inside such a def, and `.class` / `is_a?`
on the object (`test/singleton_class_object.rb` prints all three).

## Result (measured)

Hypothesis CONFIRMED for the emitter piece, and the bucket count corrected:

* `SPINEL_CRYSTAL_WHYS=1` over all 171 corpus programs mentioning `class <<`
  leaves exactly TEN whose only reason is `` `class << obj` ``, and of those
  only `test/singleton_class_object` has a non-self receiver. The rest are
  `class << self` bodies with `attr_accessor` on a module (the parked
  module-singleton accessor dispatch), a class-body local statement, a `def`
  inside `if`, and a reopened builtin (n137's parked class-value case). So the
  census's "18 sole obstacles" was a bucket of several shapes.
* `bin/spinel --target crystal -S` on the probe emitted the C backend's
  synthesized class `Object__sg_base__sg_2` and the method inside it; the arm
  landed is exactly `cr_emit_sclass_obj` at the top-level statement loop.
* Two further divergences appeared once the node emitted, both from Ruby's
  invisible singleton class: `p W.class` printed `Widget__sg_2` and
  `W.instance_of?(Widget)` was false. Cutting `__sg_` inside
  `sp_demangle_class_name` fixes both but re-emits EVERY program (SpClassName
  is unconditional; measured as the whole-corpus manifest delta), so it was
  reverted and the singleton knowledge stayed at two call sites:
  `cr_sg_birth_class` + the `.class`/`instance_of?` arms.
  A second measured case: `o = Object.new; def o.m; end; o.instance_of?(Object)`
  is TRUE in CRuby, and the Object/new stand-in's birth class is named
  `Object`, so the static comparison answers it.

Final: manifest delta exactly ONE program (`test_singleton_class_object`
REFUSED->PASS, byte-identical to CRuby 4.0.9), 236-program subset re-run with
that one transition and no PASS lost, gate green (`agree=154`).
