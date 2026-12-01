# n179 — `super` into a program MODULE (include chain)

## Hypothesis

`test/super_into_included_module.rb` and `test/unresolved_super_value.rb` (and
the rest of the 18-program `super` bucket) refuse only on
`a `super` in a class whose superclass has no superclass` from
`cr_super_ok` in `src/codegen_crystal.c`. The emitter DOES emit
`include ::Greet` for a program module (`cr_include_decl`), and Crystal's own
lookup order matches Ruby's (`include M1; include M2` looks M2 up first), so a
verbatim `super` resolves through an included module. `cr_super_ok` only ever
walked the SUPERCLASS chain, so it never saw the module target.

The one place the two languages differ: Crystal's `super` whose chain has no
such method is a **compile error**, where Ruby raises `NoMethodError` at the
call. So a target must be proven before the verbatim spelling is used.

## Probes (Crystal 1.21, CRuby 4.0.9)

```
module Greet; def hi; "hi"; end; end
class C; include Greet; def hi; "[" + super + "]"; end; end
puts C.new.hi            # => [hi]                        (Crystal == CRuby)
```

```
module M1; def tag; "M1"; end; end
module M2; def tag; "M2(" + super + ")"; end; end
class F; include M1; include M2; def tag; "F[" + super + "]"; end; end
puts F.new.tag           # => F[M2(M1)]                   (Crystal == CRuby)
```

Nested module includes and `extend` chains also agree:

```
module M1; def t; "M1"; end; end
module M2; include M1; def t; "M2(" + super + ")"; end; end
class F; include M2; def t; "F[" + super + "]"; end; end   # F[M2(M1)] both
module Base; def who; name; end; end
module Wrap; def who; "<" + super + ">"; end; end
class Parent; extend Base; extend Wrap; end
class Child < Parent; end -> Parent.who/Child.who == "<Parent>"/"<Child>"
```

A module's `super` with NO target is lazy in Crystal: the program COMPILES as
long as the method is never instantiated, and fails with
`undefined method 'tag' for Object` when a class that includes it calls it
(probed: `class G; include M2; end; G.new.tag` -> build error). So every
includer's chain must show a target.

`prepend` inside a MODULE is rejected by Crystal outright
(`prepend P1` in a module body), so a module-level prepend chain stays refused.

## Design (accept-only; never removes an existing acceptance)

Add to `src/codegen_crystal.c`, before `cr_super_ok`:

- `cr_anc_module(g, m, out, n, max, depth)` — push module `m` then its own
  included modules, last included first (Crystal's order).
- `cr_anc_after(g, k, out, n, max, depth)` — push everything after level `k`:
  its includes, then the emitted superclass and everything after it.
- `cr_own_instance_def(g, cid, name)` — the class's OWN def of the name
  (not an include/extend/prepend copy, not compiler-synthesized).
- `cr_chain_def_after(g, chain, n, from, name)` — first entry at/after `from`
  that carries such a def.

Then one accept-only arm in `cr_super_ok`, after the exception-superclass
block and before `if (par < 0)`:

- the enclosing method is an instance method of a CLASS: build the chain, and
  if a module/class after the class defines the name, validate arity/block and
  return 1 (or 2 for the captured-block wrapper);
- the enclosing method is an instance method of a MODULE: for EVERY class
  whose chain contains the module, the entry after it must define the name
  (all must agree on the shape); if NO class reaches the module the method is
  unreachable, so the `super` is emitted as Ruby's run-time raise.

Falling through keeps every existing acceptance and refusal intact.

## Diff

(see `git show` of the commit; the shape is the four helpers plus one arm)

## Result (measured at this HEAD)

Manifest delta is exactly **4 programs** (2,576 emitted / 6,583 refused of
9,159):

| program | before | after |
|---|---|---|
| `test/super_into_included_module` | REFUSED | **PASS** (byte-identical) |
| `test/unresolved_super_value` | REFUSED | **PASS** (byte-identical) |
| `test/byref_param_rebound_fresh_handed_on` | REFUSED | **PASS** (byte-identical) |
| `test/super_arg_handle_pull` | REFUSED | BUILDFAIL (next seam: the SpStr handle) |

0 regressions, 0 new DIFF.

### What the rest of the 18-program bucket still needs (measured, do not
### re-derive)

Every remaining member still refuses on the same `super` reason, and each is a
DIFFERENT chain this walk deliberately does not model:

- `class_method_super_keeps_receiver`, `super_extend_inherited_block`,
  `class_inherited_extend_struct`, `new_receiver_call_skips_class_prepend_chain`
  — a class method's (or an `extend`ed module's) `super` walks the METACLASS
  chain (`extend A; extend B` looks B up first in both languages, probed), so
  the walk needs the singleton side of `ClassInfo.extended_mods`;
- `extend_inherited_module_and_yield_chain` — the same, plus Crystal's block
  overload resolution: `Q.who { }` where the FIRST-looked-up module's `who`
  takes no block and a later one yields picks the YIELDING one (probed:
  `A1#who` yields, `B1#who` does not, and `Q.who { }` ran A1 although Ruby runs
  B1) — a divergence a static chain walk cannot fix;
- `singleton_class_prepend_in_body` — `singleton_class.prepend(M)` and
  `singleton_class.include(M)` (the analyzer records the mixin, the emitter has
  no metaclass chain), so it now keeps its refusal where an unguarded dead-`super`
  raise made it PASS by luck (the `const_missing` that holds the `super` is
  never called);
- `cls_fact_super_builtin_answers_self` (`def freeze; super; end`) — `freeze`
  is on Object's public surface and Crystal's Object has no `freeze` at all, so
  it needs Ruby's `self` answer, not the raise;
- `respond_to_builtin_literal_beside_override`, `respond_to_missing_builtin_probe`
  — same shape for `respond_to?` / `respond_to_missing?`; the emitter's static
  `respond_to?` table would have to answer with `self`;
- `poly_new_struct_arm` — a `Struct.new` block's own `initialize` calling
  `super(...)`, which reaches the generated constructor;
- `base_exception_message_under_nonstring_override`, `exception_message_override`,
  `gc_fresh_receiver_eq_exc_rooted` — deliberately refused: the exception
  `super` path's measured DIFFs (the n510 comment).

A `super` in a module that is mixed in only through `extend`/`prepend`/
`singleton_class` therefore still refuses, instead of emitting a raise that a
real target would contradict.

