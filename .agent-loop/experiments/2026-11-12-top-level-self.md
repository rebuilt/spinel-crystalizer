# Top-level `self` in a Crystal program

Iteration 930, item: `test/issue_3035` (9 lines).

## Hypothesis

CRuby's top-level `self` is the `main` object of class Object. Crystal has no
`self` in a top-level scope -- neither in the program body nor inside a
top-level `def` -- so the emitted `self.class` fails to build with
`there's no self in this scope`. If `.class` on that self answers Object's
class VALUE (`SpClassName.new("Object")`), the program's four lines follow:
`p` renders `Object`; `const_get(:MissingXYZ)` on the class value misses every
program constant and `sp_const_get` raises Ruby's
`NameError: uninitialized constant MissingXYZ`; `e.class` maps back through
`sp_class_of_exc` (which reads `SpNamedError#rname`); a top-level `def topm;
self.class; end` answers the same class value.

## Commands and result

```sh
bin/spinel --target crystal test/issue_3035.rb -S > p.cr
# emitted: p(sp_class_of_exc(self)) / self.class().const_get(:MissingXYZ)
#          def topm() self.class() end      -> Crystal: there's no self in this scope
```

Hand patch (three edits): `p(SpClassName.new("Object"))`,
`sp_const_get(:MissingXYZ)`, `def topm() SpClassName.new("Object") end`, plus
the gated `SpNamedError` class and the
`return SpClassName.new(x.rname) if x.is_a?(SpNamedError)` line in
`sp_class_of_exc` -- both emitted automatically once `uses_const_get` /
`uses_named_error` are set. Result: byte-identical to CRuby.

## Implemented

- `cr_top_self(g, id)`: an `NK_SelfNode` with `cur_class < 0` whose own AST
  scope has `class_id < 0` (a class-body statement's self is its class, so it
  keeps the old path).
- `.class` on such a self emits `SpClassName.new("Object")`.
- `cr_top_self_class(g, recv)`: a zero-argument, blockless `class` call on a
  top-level self; the `const_get` arm accepts it, so Object's class value
  reaches the existing `sp_const_get` dispatch.

Emission delta over all 9,159 programs: exactly `test_issue_3035` (one
manifest row). No other program spells a top-level `self.class`.

## Verdict

`test_issue_3035` BUILDFAIL -> PASS (byte-identical, exit 0). Gate green; no new
DIFF.
