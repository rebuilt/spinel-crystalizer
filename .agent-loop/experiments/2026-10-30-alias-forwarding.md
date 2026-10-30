# Ruby `alias` as a forwarding method (iteration 303) -- measured, reverted

## Hypothesis

`alias new old` inside a class body is one of the "side-effecting statement in a
class/module body" refusals (129 sole-obstacle programs; 9 of them contain an
`alias`). Ruby's alias copies the method; Crystal's `alias` is a TYPE alias, so
the copy could be emitted as a forwarding method (`def new; old; end` for the
zero-argument shape, which is the common `alias to_s wrapped_string`).

## Probe

```
Crystal `alias bar foo` -> "expecting token 'CONST', not 'bar'"  (type aliases only)
a forwarding `def bar; foo; end` compiles and answers foo's value
```

## Result

The change compiles and un-refuses the four programs whose first obstacle was an
alias in a class body:

```
REFUSED -> BUILDFAIL  test_builtin_reopen_alias_yield
REFUSED -> BUILDFAIL  test_module_function_of_alias
REFUSED -> BUILDFAIL  test_yield_receiver_builtin_alias_captured
REFUSED -> DIFF       test_alias_to_reader_call
```

No PASS. The three build failures are alias-of-a-yielding-method bodies the
forwarding shape does not describe (the aliased method takes a block), and the
DIFF is the reader-alias program answering differently. Since the rung costs
four metric slots and gains nothing, it is reverted. A correct `alias` needs the
aliased method's parameter shape (a lookup the emitter does have for `def`s but
not wired here), so it is parked with this measurement.

## State

No source change; the tree stays at `c7655d48f` and the counts at **PASS
1,200**, DIFF 56, BUILDFAIL 333, REFUSED 6,348.
