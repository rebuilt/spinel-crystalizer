# 2026-11-03 — builtin-class VALUE surface: measured and REVERTED (no source change)

Frontier item (3) was `.class` of a CONTAINER value
(`test_root_constant_shadowed_by_module`), plus the broader "builtin class
constant in a value position" surface.

## Measured first — what the shape actually does at HEAD

Probe (`/tmp/exp/cls3.rb`):

```ruby
def h = [1, 2].class
p h
def g = {}.class
p g
p([1].class == Array)
p({}.class == Hash)
```

At HEAD the whole program is **REFUSED** (`method 'class' is not in the Crystal
subset` at the comparison line): the `.class` arm only answers through the
`sp_class_of_exc` name shim inside a RENDER context, and a comparison operand is
outside it. So the target is a named refusal, not a silent divergence.

## Attempt 1 — container literals always take the name shim

`p({}.class)` in a method body emitted the raw Crystal `.class`, whose rendering
is `Hash(SpValue, SpValue)`; taking the shim answers `Hash`. MEASURED: the
manifest delta was **ZERO programs** (no corpus program has a container-literal
`.class` in a non-render context), and it turned the refused comparison shape
into a WRONG ANSWER (`sp_class_of_exc([1]) == Array` compiles and answers false,
where Ruby answers true). Reverted.

## Attempt 2 — exempt comparison operands

Guarding the fold to non-comparison positions restored HEAD's refusal for the
comparison shape (measured probe), so it changed nothing in the corpus either.
Reverted with attempt 1: the correct fix is the parked class-value model (every
`.class` answers an `SpClassName`, and a class constant compared against it is an
`SpClassName` too), which is larger than one iteration's measured scope.

## Consequence

`test_root_constant_shadowed_by_module` keeps its DIFF and needs BOTH a container
value's `.class` and a class constant in a method's value position
(`p(C.new().j())` renders `Int` for `Integer`) — two seams of the same model.
No source change this turn; the tree is at HEAD and the gate is green.
