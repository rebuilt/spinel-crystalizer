# 2026-11-13 — Ruby's DEFAULT `<=>` for a program class (iteration 3 / loop 36)

Item: `test/boxed_comparable_builtin_default.rb`, the one DIFF at HEAD whose
blocker was already named. `sp_rel_any` (iteration 922) had an arm per class
that defines an ordered operator itself, and one per class that `include
Comparable` WITH its own `<=>` (iteration 922's `cmp_only`). A class that gets
Comparable and defines NEITHER fell to the dispatch's `else`, Ruby's NoMethodError:
`Unhandled exception: undefined method '<=' for an instance of NumericDefault`,
where CRuby's line is `ArgumentError`.

## The semantics (probed by the driver at iteration 35, re-read here)

```
Comparable.instance_methods(false)   # [:clamp, :between?, :<=, :>=, :==, :<, :>]
Object.instance_method(:<=>).owner   # Kernel   (Object#<=> IS ==-based)
Numeric.instance_method(:<=>).owner  # Numeric  (identity: nil for distinct objects)
class CD; include Comparable; def ==(o) = true; end   CD.new <=> CD.new  # 0
class CE;                     def ==(o) = true; end   CE.new <=> CE.new  # 0
                                      CD.new <= CD.new # true
                                      CE.new <= CE.new # NoMethodError
S = Struct.new(:a) { include Comparable }              S.new(1) <=> S.new(1) # nil
```

So the default `<=>` of a program class is `self == obj ? 0 : nil` when the
class defines its OWN `==` (Comparable is not what supplies `<=>`, and a class
that only INHERITS `==` while Comparable is reachable finds Comparable's own
`==`, which re-enters `<=>` and answers nil), and nil otherwise. Ruby's
Comparable then answers the four ordered operators from that `<=>` and raises
`comparison of X with Y failed` for the nil. A builtin superclass that defines
`<=>` (`Numeric`) shadows Kernel's, so such a subclass declines whatever its
own `==` answers — which is why `NumericDefault` is nil, not 0.

## Discriminating probes (emit-only, `bin/spinel --target crystal … -S`)

`probe1.rb` — `AA < Numeric` with its own `==`; `BB` with `include Comparable`;
`CC = Struct.new(:a) { include Comparable }`; `DD = Data.define(:a) { include
Comparable }`; `EE` with its own `==` and no Comparable.

1. First version of `cr_class_reaches_comparable` (own `include` + the WRITTEN
   superclass name only): arms appeared for `AA`? no — for `BB` only. Two
   separate causes:
   - `class Numeric; def default_marker = true; end` makes `Numeric` an INDEXED
     class, so the ancestor walk lands on a ClassInfo whose NAME is `Numeric`
     and whose written superclass is absent: the builtin facts have to be read
     from the class's own name as well (`is_builtin_reopen` gates that, so a
     user class named like a builtin cannot claim it).
   - `CC`/`DD` got no arm at all: `cr_class_includes_comparable` reads the
     include from the PARENT MAP, and the body of a `Struct.new do … end` never
     completes to the ClassNode the analyzer synthesizes. `probe3.rb` (a Struct
     and a Data with their own `==`) proved the class loop itself reaches them
     (`def_node >= 0`, both got the `sp_cmp_any` arm), so the include is read
     DOWN the class-node subtree instead (`cr_class_body_includes_comparable`,
     not recursing into a nested class). With both fixes `AA`, `BB`, `CC`, `DD`
     get the `sp_rel_any` arm and `EE` correctly does not.
2. `sp_cmp_any` gained `if x.is_a?(C) … return 0 if x == y` per default-compare
   class, NOT an `sp_cmp_user` overload: the union site resolves overloads
   statically, so an overload would never be picked for `xs[i] <=> xs[j]` —
   which is exactly where the expected `0` for `ObjectDefault` lives.
3. Crystal's `Comparable` operators answer `false` when `<=>` answers nil
   (`share/crystal/src/comparable.cr`), so a class whose synthesized `<=>` was
   changed to nil would build a program whose comparisons silently diverge; the
   synthesized `<=>` is left as it is and `sp_rel_any` spells Ruby's default
   itself (a nil answer becomes `sp_rel_fail`, a 0 decides the operator).

## Result

`test_boxed_comparable_builtin_default` BUILDFAIL-at-baseline / DIFF-at-HEAD →
**PASS**, byte-identical to CRuby (`diff -u` clean, exit 0). Emission manifest
delta is exactly TWO programs: the target and
`test_call_plan_poly_operator_override`; both run through the corpus harness as
PASS, and iteration 922's two canaries (`test_poly_user_relop_no_coerce`,
`test_time_cmp_nilable_operand`) hold PASS.

## Residual (recorded, not shipped)

- `a <= a` for a class that declines (no own `==`): Ruby's `rb_equal` has an
  identity fast path, so `<=>` answers 0 and the operator is true; the arm
  raises ArgumentError. No corpus program compares such an object to itself.
- An `==` with a CONCRETE parameter type is not claimed (the dispatch hands the
  union to it), so such a class keeps today's NoMethodError-for-operators.
- The `<=>` the emitter synthesizes for a Comparable class without one still
  raises NoMethodError (Ruby answers nil); it is unreachable for the poly/union
  sites, which read `sp_cmp_any`, and changing it would build Crystal's
  silently-false Comparable.
