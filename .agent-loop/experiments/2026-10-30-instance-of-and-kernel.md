# `instance_of?` and `is_a?(Kernel)` (iteration 281)

## Hypothesis

The frontier's named candidate: the three sole-obstacle programs refused at
`method 'instance_of?' is not in the Crystal subset` (the is_a?/kind_of? arm
handles only those two names and falls through for instance_of?). Ruby's
`instance_of?` is the EXACT-class question, so Crystal's `is_a?` is not a drop-in
(it follows the hierarchy), and the chain-aware `kind_of?` translation must not
apply. A bare `instance_of?(Parent)` inside an inherited method must answer
false for a subclass instance.

## Probe

CRuby 4.0.6 vs Crystal 1.21:

```
Ruby:   5.instance_of?(Integer) true; (Numeric, Comparable, Kernel,
        BasicObject, Object) false; 1.5.instance_of?(Float) true;
        "hi".instance_of?(String) true; :hi.instance_of?(Symbol) true;
        Dog.new (a subclass) .instance_of?(Animal) false
Crystal: 5_i64.is_a?(Int) true; Int includes Comparable (is_a? true, exact
        false); .is_a?(Nil) is false; (a | b).class == A compiles;
        nil.is_a?(Array) is false (a nilable container read is exact)
Crystal has no `Kernel` constant: `5_i64.is_a?(Kernel)` is a build error
        (undefined constant Kernel).
```

## Result

The is_a?/kind_of?/instance_of? arm now takes a bare receiver for
`instance_of?` only, and a constant argument decides:

- a user class / Struct class → `(recv.class == C)` (or `self.class == C` for a
  bare call), because an inherited method still sees `self` as the base class;
- a user module → `false` (never an instance's exact class);
- the ancestor names Object/BasicObject/Numeric/Comparable/Kernel → `false`;
- the exact builtin classes (Integer→Int, Float→Float64, String, Symbol, Array,
  Hash, Range, NilClass→Nil, Time) → `recv.is_a?(<type>)`, exact because the
  subset has no subclasses of them (and nil answers false);
- a boxed scalar (`cr_node_is_spvalue`) keeps its refusal (`.class` is the
  wrapper's).

The same arm already emitted `is_a?(Kernel)` / `kind_of?(Kernel)` for Ruby's
Kernel module, which Crystal has no constant for; the Object/BasicObject true
fold now includes Kernel (every value in the subset is an Object, and
BasicObject instances are refused), which fixes a latent BUILDFAIL.

Measured over all 65 programs mentioning `instance_of?`, `is_a?(Kernel)` or
`kind_of?(Kernel)`:

```
REFUSED -> PASS    test_bundle_poly
REFUSED -> PASS    test_instance_of_in_inherited_method
BUILDFAIL -> PASS  test_is_a_descendant_runtime     (the Kernel fold)
REFUSED -> BUILDFAIL test_nilable_container_class_tests
```

The last one advances past instance_of? to an unrelated gap (`@h = nil` on an
ivar the analyzer typed `Hash(String, Int64)` — the parked nilable-ivar model).
No PASS lost, no new DIFF. Manifest delta is exactly the four programs (one
CHANGED, three NEW-EMIT). Expected at HEAD: **PASS 1,158**, DIFF 57,
BUILDFAIL 318, REFUSED 6,404.
