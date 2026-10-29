# A user class that defines upcase/downcase/capitalize/swapcase under a poly receiver

Date: 2026-10-29 (iteration 237)
Frontier item: STATE "Next item" #0, the second runtime gap exposed by iteration
234 — `test_toplevel_def_private_on_object` raised
`undefined method 'upcase' for an instance of Shout`.

## Hypothesis

A zero-argument case-mapping call on a poly/union receiver goes through
`sp_case_op0`, whose only real arm is `String` and whose fallback raises
`NoMethodError`. A user class that defines the method itself (the test's
`class Shout; def upcase = "SHOUT"; end`) therefore raised even though Crystal
has the method. The program's `def either(v) = v.upcase` parameter is
unannotated, so Crystal monomorphizes it per call site — one instantiation is
`String`, the other `Shout` — which means a `Shout` overload can be selected.

## Experiment 1 — the emitted dispatch

`crystal build` of the emitted program failed at

```crystal
def sp_case_op0(x : String, name : String) : String   # only arm
...
def sp_case_op0(x, name : String)                     # fallback: raise
```

Calling `sp_case_op0(v, "upcase")` with `v : Shout` picks the fallback.

A hand-written overload in a copy of the emitted file

```crystal
def sp_case_op0(x : Shout, name : String) : String
  case name
  when "upcase" then x.upcase
  else raise NoMethodError.new("undefined method '#{name}' for an instance of Shout")
  end
end
```

makes the program build and print CRuby's answer, confirming the overload route
works even though the parameter type is a union across call sites (Crystal
instantiates per call site).

## Implementation

The prelude emitter now walks the compiler's classes and, for every user class
that defines one of `upcase`/`downcase`/`capitalize`/`swapcase` as an instance
method, appends one `sp_case_op0` overload whose `case name` arms are exactly
the names that class defines. Anything else raises the same NoMethodError text
the String arm's miss produces. Class methods (`def self.upcase`) and modules
are skipped; the emitted name comes from `cr_emitted_class_name`, the same
qualified spelling `class X` uses.

The first attempt failed to compile twice: the prelude generator holds the
`CrGen` by value (`g.c`, not `g->c`), and the restructured `if` lost its closing
brace.

## Experiment 2 — the corpus

The emission manifest delta is exactly one program
(`test_toplevel_def_private_on_object`, CHANGED). Corpus run over it:
**BUILDFAIL → PASS**, output byte-identical to CRuby. No other program's emitted
text changed, so no other status can move.

## Conclusion

Landed. Expected at HEAD: **PASS 1,112**, DIFF 73, BUILDFAIL 335, REFUSED
6,417.
