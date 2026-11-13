# A subclass's `super` reaches a method the program defines on Object

Iteration 958, item `test/super_to_object_method` (REFUSED, two reasons:
`a `super` in a class whose superclass has no superclass` and
`a `super` with a block argument`).

## Hypothesis

A program class written with no superclass (`class A`) has Ruby's Object as its
parent. The emitter spells such a class as a bare Crystal `class A`, whose
ancestor chain ends at Crystal's `Object` — and a program's `class Object` IS
that class when emitted. So a forwarding `super` from A resolves against the
program's `Object#describe`, and `super { |v| ... }` passes a real block.

Two conditions must hold for the translation to be a translation:

1. the program really defines that instance method on the core Object class
   (`cr_program_object_method`), and its required/optional shape admits the
   forwarded argument count;
2. the enclosing class has NO written superclass. If the Ruby parent is a
   builtin/non-emitted class (`class S < String`), Ruby's `super` goes THERE,
   not to Object, so the fallback must not fire; the enclosing class must also
   not BE the Object class (`super` in Object's own body goes to
   Kernel/BasicObject, not to Object's redefinition) and must not be a module
   (`super` there is dynamically the includer's next ancestor).

## Probe

Hand-written Crystal in `/tmp/exp/super_obj/p.cr` (handed over by iteration
956), byte-identical to `test/super_to_object_method.rb.expected`:

```crystal
class Object
  def describe(x = 1); "obj #{x} #{sp_class_name(self)}"; end
  def each_twice; yield 1; yield 2; end
end
class A
  def describe(x = 5); "A(" + super + ")"; end
  def each_twice; super { |v| yield v * 10 }; end
end
class B < A
  def describe(x = 7); "B[" + super(x + 1) + "]"; end
end
```

`p.bin` prints `"A(obj 5 A)"`, `"B[A(obj 8 B)]"`, `"B[A(obj 1 B)]"`,
`[10, 20]`.

After the emitter change (one new helper `cr_super_object_parent` consulted from
`cr_super_ok` when `par < 0 && self->parent < 0`, plus block emission in the
`NK_ForwardingSuperNode` arm), the emitted program compiles and is
BYTE-IDENTICAL to `.expected`:

```
$ bin/spinel --target crystal test/super_to_object_method.rb -S > p.cr
$ crystal build --release -o p.bin p.cr && ./p.bin | diff - .expected
(no output)
```

The emitted bodies are exactly what the probe expects:

```crystal
def describe(x : Int64 = 5_i64)
  ("A(" + super) + ")"
end
def each_twice(&)
  super do |v|
  yield(sp_mul_any(v, 10_i64))
end
```

## Scope measurement

- Manifest delta is EXACTLY one program (`test_super_to_object_method`); no
  other corpus program's emitted text moves, so no other program can change
  status.
- The 141 corpus programs whose file name mentions `super` re-ran through
  `scripts/crystal_corpus.sh`: 19 PASS / 1 BUILDFAIL / 121 REFUSED, with the
  target the only transition (REFUSED→PASS). The other PASSes were already
  PASS at HEAD (their emitted hashes did not change; the in-tree baseline file
  predates several adoptions).
- The other corpus programs that both reopen `class Object` and contain a
  `super` are unaffected by construction: `ivar_reflection_object_wide_super`
  and `respond_to_missing_builtin_probe` have the `super` inside Object's own
  body (excluded), `included_module_super_to_object_from_builtin` inside a
  module (excluded), and `builtin_arity_reach` only mentions `superclass`.

## Result

Gate green (`scripts/crystal_agent_gate.sh`). PASS 1,890 → 1,891 at HEAD;
REFUSED 7,126 → 7,125; no new DIFF, no PASS regression.

## Residual (reached by no corpus program)

- A `super` inside a module that is included into a class: Ruby's target is the
  includer's next ancestor; the Object fallback is withheld because the arity
  cannot be proven statically there.
- A block on a `super` whose parent is an EMITTED class stays refused
  (`a `super` with a block argument`); only the Object-parent form is claimed.
- A `super` inside `class Object`'s own method (Kernel/BasicObject target)
  remains refused/BUILDFAIL as before.
