# 2026-10-28 — `self.class` as a static rewrite: measured, unsound

Item: the `class` refusal family (21 sole-obstacle programs, 11 of them
`self.class`), the largest remaining cheap-looking rung.

## Hypothesis

The backend refuses inheritance's `super`, so I expected `self.class` inside an
instance method of class C to be exactly C, and rewrote it to the class
reference (`Foo.name`, `Foo.new`, `Foo.label`, `"#{self.class}"` then answer
Ruby's; Crystal's own `self.class` is a metaclass that carries generic arguments
and has none of those methods).

## Measurement

The rewrite fired for 7 of the 19 `self.class`/`class` programs. Corpus run on
those 7 (all REFUSED at baseline):

```
0 PASS   5 DIFF   2 BUILDFAIL
```

and the DIFFs expose why the premise is wrong:

- `bundle_classd_36` prints `BASE BASE` where CRuby prints `CHILD GRANDCHILD`:
  the program DOES emit Crystal subclasses (`class Child < Base`, line 78), so
  the run-time class is not the lexical one. The static rewrite is **unsound**
  wherever a program subclasses (the emitter supports `< Parent` for simple
  shapes; only `super` is refused).
- `qualified_class_ruby_name` shows the other half: the emitted class reference
  inside a module is double-qualified (`Brainfuck::Brainfuck__Array`), so the
  rewrite needs the leaf spelling, not the qualified one.

No program became PASS, and 5 REFUSED→DIFF would be unlandable, so the change is
reverted (tree clean).

## Conclusion

`self.class` needs a real class-object model (a run-time class tag on
instances), not a lexical rewrite — the same rung as `Object#class` on a boxed
value and `Class#method`. Recorded in BLOCKERS.md. The remaining frontier is
value-model work: Proc/lambda, Method and Class objects, Rational/Complex, poly
dispatch, nilable ivars, boxed literals.
