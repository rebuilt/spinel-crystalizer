# `test/ivar_reflection_object_wide_super` — the boxed `<<` was the LAST of four seams

## Hypothesis (from the handoff)

The program stops at `undefined method '<<' for SpValue`; one gated helper
(an `SpValue` holding a mutable `SpStr` appends in place; an immutable String
takes Ruby's `FrozenError`; every other kind NoMethodError) plus the emitter arm
that claims `<<` on an ivar-get result is the whole rung. The handoff had
hand-patched `s.sp_send("<<", [sp_box("!")])`, which BUILT and then raised
`undefined method '<<' for SpStr` at run time.

## Experiment

```
bin/spinel --target crystal test/ivar_reflection_object_wide_super.rb -S > prog.cr
crystal build --release -o prog.bin prog.cr && ./prog.bin
```

The emitted program (before any change):

```crystal
class Object
def instance_variable_get(x : Symbol)
  ((sp_ivar_get((self), x) || :none))
end
end
...
s = sp_ivar_get((Plain.new()), :"@p")      # the CALL SITE bypasses Object's method
s.<<("!")                                  # SpValue has no <<
p(s, sp_ivar_get((Plain.new()), :"@q"))    # prints nil, CRuby prints :none
```

Hand-patching only the `<<` line to a working boxed append (my first patch, with
`sp_send`) BUILDS and RUNS, and prints

```
"pl!"
nil            <-- expected :none
"pl"
nil            <-- expected :none
nil            <-- expected :none
```

so the handoff's "no further seam is expected" was wrong: two more seams sit
BEFORE the append.

1. The emitter's `instance_variable_get` arm claimed the user's call
   (`cr_user_method_ok` is false for a program method on `Object`, because the
   program's `Object` class is not in Plain's emitted parent chain), so the
   program's own `(super(x) || :none)` wrapper never ran.
2. Inside that wrapper the analyzer's `super` rewrite is
   `self.instance_variable_get(x)` with `self` statically `Object`, so Crystal
   resolved `sp_ivar_get(self, x)` to the GENERIC overload and always answered
   `SpValue.new(nil)`.
3. `super(x) || :none` was emitted as a raw Crystal `||`, and a boxed nil is
   TRUTHY in Crystal, so the `:none` fallback could never fire.

A hand patch of all four pieces (call sites kept as method calls, the wrapper
body as `sp_or(sp_ivar_get_dyn(self, x)) { sp_box(:none) }`, a per-class
`sp_ivar_get_dyn`, and the boxed `<<`) is byte-identical to CRuby:

```
"pl!"  :none  "pl"  :none  :none
```

## What landed

1. `cr_program_object_method` — the program defines an instance method `name` on
   the core Object class. `cr_user_method_ok` (public) accepts such a method for
   a qualified call, because Crystal's `Object` is every type's ancestor. The
   arms that dispatch an Object method THEMSELVES (`sp_count0`, `sp_count_x_any`,
   which read `has_obj_count`) use the new `cr_user_method_ok_own` (the chain
   answer without the Object step); with the broad form alone
   `test_poly_string_count_object_count` regressed PASS→BUILDFAIL on
   `String#count` (Crystal's arity-0 `count` does not exist).
2. `cr_reopened_builtin_method` / `cr_class_reopened_method` — a program that
   reopens a BUILTIN class (`NilClass`, `Numeric`, ...) with the same name is not
   modelled, so the Object-method acceptance is withheld and the call keeps its
   refusal. Measured without this guard: `test_nilclass_numeric_reopen_over_object`
   turned REFUSED→DIFF (`nil.kind_tag` answered Object's `"object"` instead of
   NilClass's `0`, and `x.kind_tag` raised NoMethodError).
3. `cr_call_is_builtin_ivar_get` — one predicate for "the emitter routes this
   call to the reflection helper", used by the arm AND by `cr_or_needs_truthy`
   (so the `||` goes through `sp_or`).
4. `cr_self_in_core_object` + `sp_ivar_get_dyn` (a gated `case` over the classes
   that have a reader): the `super` inside Object's own body dispatches on the
   RUNTIME class.
5. `sp_ivar_get_shovel` (gated, `cr_scan_ivar_get_shovel` runs before the frozen
   helper section so `class FrozenError` is known): an `SpStr` appends in place
   through the shared handle and answers the box; a plain String is this model's
   frozen String (Ruby's `FrozenError`); an Integer is `Integer#<<`; every other
   kind raises Ruby's `NoMethodError`.

## Blast radius

The manifest delta is exactly the 11 corpus programs that reopen `class Object`
or `module Kernel`:

| program | before | after |
| --- | --- | --- |
| `test_call_plan_builtin_object` | REFUSED | PASS |
| `test_ivar_reflection_object_wide` | REFUSED | PASS |
| `test_ivar_reflection_object_wide_super` | BUILDFAIL | **PASS** (the target) |
| `test_object_method_ivar_string` | REFUSED | PASS |
| `test_object_receiver_include_unrelated_def` | REFUSED | PASS |
| `test_object_reopen_poly_dispatch` | REFUSED | PASS |
| `test_open_class_object` | REFUSED | PASS |
| `test_poly_each_reopened_object` | REFUSED | PASS |
| `test_kernel_reopen_public_receiver` | REFUSED | BUILDFAIL (`there's no self in this scope`) |
| `test_object_method_ivar_append_handle` | REFUSED | BUILDFAIL (`sp_concat_n`'s generic body) |
| `test_object_reopen_implicit_self` | REFUSED | BUILDFAIL (`there's no self in this scope`) |

8 gains (7 REFUSED→PASS, 1 BUILDFAIL→PASS), 0 PASS regressions, 0 new DIFF.
The three exposures are each program's next seam and are recorded in STATE.

## Residuals (reached by no corpus program)

- a receiverless call of a program's Object method (bare, inside a class body) is
  still not accepted: `cr_user_method_ok`'s bare branch has no Object step.
- `instance_variable_set` / `_defined?` / `instance_variables` get the same
  Object-wide treatment only through `cr_program_object_method` where they are
  already spelled; the `super` of a `_set` inside Object still resolves
  statically.
- `sp_ivar_get_shovel`'s boxed-container arm: an `SpBox` holding an Array
  raises NoMethodError where Ruby appends (the parked boxed-container model).
- a top-level `self.m(...)` (the two `there's no self in this scope` exposures)
  needs the top-level self model, not this rung.
