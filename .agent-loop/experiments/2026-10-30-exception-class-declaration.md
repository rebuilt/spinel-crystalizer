# The exception-class declaration rung (iteration 287) -- measured and disproved

## Hypothesis

The frontier's largest untouched refusal bucket is "the exception class 'X' has
no Crystal equivalent" (118 sole-obstacle programs, 105 of them naming
TypeError, NoMethodError, NameError, RangeError or FloatDomainError). Since the
emitter already declares and raises those five classes in its own helpers
(`class TypeError < Exception`, sp_send_any's NoMethodError, the constant-read
NameError, the range helpers' RangeError/FloatDomainError), a `rescue` clause
naming one of them could map exactly to that class. The cheapest experiment:
extend `cr_exception_name` with the five names, record a bitmask when a rescue
clause uses one, and emit the conditional declaration after the body (the
emitter's "appended only when used" blocks run after the body, so flags set
during body emission are visible). A user class of the same name keeps its own
(no duplicate declaration).

## Measurement

The change compiles (`class TypeError < Exception` twice is legal Crystal,
probed) and the 105 programs all emit. Measured over exactly those 105:

```
REFUSED -> PASS        1   (test_array_unresolved_inspect_no_segv)
REFUSED -> BUILDFAIL  85
REFUSED -> DIFF       18
REFUSED -> REFUSED     1
```

The +1 PASS is a program whose rescue never fires (`repeated_permutation` is
implemented). The 85 build failures are the point: the rescue refusal was
HIDING the body's real gap — `{0 => 1}.at(...)`, a boxed method with no Crystal
form, an untyped receiver — and emitting the clause lets those reach
`crystal build`. The 18 DIFFs are worse: programs that now build but answer
differently (nil array elements, poly `step`, a regexp match on a non-String),
i.e. new divergences that would each need an inventory row.

Every one of those is the *dependent* rung: the Ruby operation that should
raise the exception needs the dynamic-dispatch seam (`CR_POLY_DISPATCH`, the
boxed-parameter/union-receiver path) to raise `NoMethodError`/`TypeError`
instead of shipping invalid Crystal. Mapping the class first is therefore
backwards.

## Result

Reverted. The tree is unchanged (`crystal_agent_gate.sh` --fast green, manifest
unchanged) and the counts hold at PASS 1,165, DIFF 56, BUILDFAIL 317,
REFUSED 6,399. The rung is recorded as blocked on the boxed-dispatch seam: once
an unknown method on a poly/boxed receiver raises Ruby's NoMethodError, the
`rescue NoMethodError` programs can be re-measured.
