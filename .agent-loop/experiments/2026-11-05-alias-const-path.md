# A constant path the analyzer resolved to a class outside its parent
(iteration 746, 2026-11-05)

## Item

The second `respond_to?` exposure: `test_class_header_alias_other_scope`
(`M::A.equal?(Foo)`).

## Measurement

```ruby
class Foo; end
module M; A = Foo; end
class A; def a = 2; end
p M::A.equal?(Foo)
```

emitted `sp_ident(M::Foo, Foo)` — the analyzer resolved `M::A` to the top-level
class `Foo`, and the path emitter kept the written parent (`M`) while printing
the resolved class's own name (`Foo`), so Crystal looked for a constant
`M::Foo` that does not exist.

## Change

`cr_emit_const_path` now checks a two-segment path whose leaf resolves to a user
class: it computes the class's emitted name and the parent's emitted name; when
the class does NOT sit under that parent (`Foo` is not `M::…`), it emits the
class's own emitted name. A path whose parent really is the class's namespace
keeps the existing walk (and the collision-name short-circuit is unchanged).

## Result

Manifest delta 2 programs: `test_class_header_alias_other_scope`
REFUSED→**PASS**, byte-identical to CRuby (`false`, `false`, `true`), and
`test_compact_class_path_same_leaf` moved to its next seam
(`class Top::Foo` inside `module M` needs a hoisted cross-namespace
declaration, still BUILDFAIL). No PASS regression, no new DIFF. Gate green
(manifest PASS, inventory PASS at 32 rows with the stale `display` row, ledger
agree=108 refuse=19 diverge=2). Counts at HEAD expected: **PASS 1,652 / DIFF
31 / EXITDIFF 2 / BUILDFAIL 264 / REFUSED 7,210**.
