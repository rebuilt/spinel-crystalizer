# `&method(:name)` as a block argument

Iteration 616 (2026-11-04), M3 item: the DIFF row
`test_cmethod_yield_method_object_block` (family `core-semantics`).

## Hypothesis

A call that takes `&method(:name)` hands a Method object converted to a block.
The emitter did not translate it: `cr_emit_block` read the BlockArgumentNode as
a block with no parameters/body and emitted an EMPTY block, so the call ran but
never invoked the method (the whole program printed only the trailing `:inst`).
Crystal has no Method type, but at a block-taking call the conversion is
direct: a real block that calls `name` with the yielded values.

## Commands and probes

```
bin/spinel --target crystal test/cmethod_yield_method_object_block.rb -S > p.cr
crystal build --release -o p.bin p.cr; ./p.bin > got.out
ruby test/cmethod_yield_method_object_block.rb > ref.out; diff -u ref.out got.out
```

Emitted before the change: `run("one") do\nend` and `each_num() do\nend` — the
method arguments were dropped, so nothing printed. 39 corpus programs mention
`&method(`, but 38 are REFUSED for other reasons; only this row and two other
REFUSED programs have `method` as their sole named blocker.

## Change

`cr_method_block_arg_target()` recognises `&method(:name)` / `&self.method(:name)`
(a Symbol argument, no other receiver). `cr_emit_block` then emits a real block
whose parameter count is the callee's `yield` arity (a user method: its scope's
yield arity; a builtin iterator: `ty_block_yield`, single-value form only) and
whose body calls `name` with those parameters. A bare call inside a class method
prefers the class-method twin of the name for the arity decision (measured: the
table order returned `K#run` beside `K.run`, yielding arity 0). Every other
block-argument expression keeps the previous path.

## Result

Manifest delta is exactly the target (1 program, HASH-only). The one-program
corpus run is PASS (was DIFF), byte-identical to CRuby. Gate green
(`JOBS=12`; ledger agree=107 refuse=19 diverge=2). Expected at HEAD **PASS
1,533 / DIFF 43 / BUILDFAIL 305**; the inventory row stays until the next
full-run adoption removes it.

Residual: a `method(:m)` used as a value (`method(:m).call(...)`, stored in a
local) is still refused by the call allowlist. A block argument that is a
stored proc or a block parameter is refused upstream (the lambda/proc and
`&blk` diagnostics), so the new arm is not hiding a different unsupported
shape behind an empty block.
