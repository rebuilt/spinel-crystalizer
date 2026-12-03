# Proc#call auto-splat (iteration 28, phase n214)

## Hypothesis

`test/proc_call_array_autosplat.rb` is refused because the lenient (non-lambda)
proc `proc { |a, b, c| ... }` is called with ONE `[1, 2, 3]` array at one site
and with three scalars at another. The pin's lenient-arity path counts that
one-argument site as a SHORT call, then demands every parameter it considers
missing be nil-safe in the body (the interpolation is not), so the literal is
never pinned and `proc` is refused. Ruby instead AUTO-SPLATS a single Array
argument across a multi-parameter non-lambda proc, so the parameter is bound.

## Probe

```
ruby -e 'f = proc { |a,b,c| [a,b,c] }
p f.call([1,2,3]); p f.call([1,2]); p f.call([1,2,3,4])
g = proc { |a,b| [a,b] }; p g.call([[1,2]]); p g.call([1])
l = ->(a,b){ [a,b] }; begin; p l.call([1,2]); rescue => e; p [e.class, e.message]; end'
```

Result:

```
[1, 2, 3]
[1, 2, nil]
[1, 2, 3]
[[1, 2], nil]
[1, nil]
[ArgumentError, "wrong number of arguments (given 1, expected 2)"]
```

So: a non-lambda proc spreads ANY single Array argument (length may differ from
the arity; a nested array spreads to its inner array + nil), and a lambda never
spreads. Crystal's `Proc#call` has a fixed arity, so only the static
array-literal case whose length EQUALS the proc's arity is expressible (the
elements become the arguments); any other single-Array site must keep an honest
refusal.

## Plan

- `cr_proc_lit_array` recognises a static ArrayNode argument (through
  parentheses, no splat elements).
- A lenient site with one argument that IS such a literal: length == arity
  counts as a full argument list (not a short call, so no nil-safety demand and
  no nil padding), and any other length keeps the refusal.
- The emitter expands the literal's elements as the `.call` arguments.
- `cr_proc_param_spell` reads the element type (not the array type) for such a
  site.
- A lambda site is untouched (strict arity still refuses).

## Result

Implemented as planned. Measured over all 754 proc-mentioning programs
(`scripts/crystal_corpus.sh`): PASS 50, REFUSED 699, BUILDFAIL 4, EXITDIFF 1.
Against the adopted baseline the transitions are the five unadopted
n212/n213 steps plus `test_proc_call_array_autosplat` REFUSED→PASS; 0 PASS
regressions, no new DIFF, no BUILDFAIL exposure. Manifest delta is exactly the
target program (2,663 → 2,664 emitted). The emitted `.cr` builds and is
byte-identical to CRuby.

A measured trap: `cr_proc_param_spell` must gate the element-type read on the
proc's arity. An un-gated version took element 0's type as parameter `a`'s type
for the one-parameter procs in `test_proc_iterator_ends_value_begin`
(`proc { |a| a.each { ... } }` called with `[1, 2]`), which made the body's
`each` fail to type check and regressed that baselined PASS to REFUSED. Ruby
does not spread for a one-parameter proc.
