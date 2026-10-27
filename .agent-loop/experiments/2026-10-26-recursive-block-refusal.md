# 2026-10-26 — refusing recursive block expansion

- Date: 2026-10-26 (driver iteration 15 / loop 56)
- Item: the M3 survey's "recursive block expansion" cluster (3 BUILDFAILs):
  `test_lowered_block_given`, `test_lowered_yield_block_value_types`,
  `test_recursive_implicit_yield_value`.
- Crystal error: `recursive block expansion: blocks that yield are always
  inlined, and this call leads to an infinite inlining`
  (`crystal/semantic/call.cr:454`), at the recursive call, e.g.
  `gen(n - 1_i64) do |x| yield x end`.

## Diagnosis

All three are self-recursive methods that `yield` and forward a block which
itself yields:

```ruby
def gen(n); ...; yield n; gen(n - 1) { |x| yield x } if n > 1; n; end
def walk(n); return yield(n) if n <= 0; walk(n - 1) { ... } ...
def countdown(n); return yield if n <= 0; countdown(n - 1) { yield } end
```

The analyzer already recognizes exactly this shape: it sets
`Scope.is_lowered_yield` (and `yields = 0`) for a self-recursive yield method
so the C backend can pass the block as a proc. The Crystal backend instead emits
a `def gen(n, &)` whose body contains a literal `yield`; Crystal's compiler
inlines the *yielding block* at the call site, and because the call is the
recursion itself the expansion never terminates.

A block that yields is the trigger — the entry call `gen(3) { |v| puts v }` (a
block with no `yield`) compiles fine and must not be refused.

## Change

In `cr_emit_call`, before any emission: when a bare call carries a block, the
callee is the current method, the callee scope has `is_lowered_yield`, and the
block body contains a `YieldNode` (`cr_node_has_kind`), refuse by name:

> a block that itself yields, passed back into the same self-recursive yielding
> method (Crystal expands such a block at every call site, so the recursion
> never ends)

The emitted placeholder is `nil`; the program is refused before Crystal runs, so
the text is never compiled. The check is confined to the recursion: calls from
top level, calls with non-yielding blocks, and non-yielding recursive methods
keep their emission.

## Result

```
test_lowered_block_given              BUILDFAIL -> REFUSED
test_lowered_yield_block_value_types  BUILDFAIL -> REFUSED
test_recursive_implicit_yield_value   BUILDFAIL -> REFUSED
```

The emission manifest changed for exactly those three programs (1,341 → 1,338
emitted, 6,598 → 6,601 refused), all previously BUILDFAIL, so no PASS can move.
Expected corpus: PASS 892, DIFF 73, BUILDFAIL **371**, REFUSED 6,601.

## Still open

Mutual recursion through yielding blocks (`a` calls `b` with a yielding block,
`b` calls `a`) is not covered: the analyzer only marks the direct-self form, and
such a program would still hit the Crystal error. It has no corpus instance
today; the next step there is a call-graph cycle check, not a syntactic one.
