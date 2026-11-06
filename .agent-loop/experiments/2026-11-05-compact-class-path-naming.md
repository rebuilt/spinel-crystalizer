# Compact-class-path naming model (iteration 729, 2026-11-05)

## Item

STATE's frontier #1: "the naming model for a top-level `class A::B` beside
nested module paths" — the 722 exposure `test_compact_class_path_namespace`.

## Measurement before the change

```
bin/spinel --target crystal test/compact_class_path_namespace.rb -S > prog.cr
crystal build -o prog.bin prog.cr
=> Error: undefined constant WebPush::Connections::Stages
```

The emitter declares a collision-renamed class under its flattened registered
name INSIDE its enclosing module:

```
module WebPush
class WebPush__Connections       # Crystal: WebPush::WebPush__Connections
  ...
  include WebPush::Connections::Stages   # undefined
```

`cr_emitted_class_name` built the same doubled spelling, so every reference
agreed with the wrong declaration. Non-colliding nested classes (`module M;
class C`) are registered by their bare leaf and already emit `M::C`, so only
the `qualify_colliding_classes` rename was wrong.

Hand-patching only the include and the `is_a?` path does NOT build: constant
paths for `WebPush::Connections::Inner`, `WebPush::Connections.new`, ... are
all spelled through the flattened names. The fix has to be the naming model,
not a site.

## Change

- `cr_emitted_seg`: a class nested in a parent emits the leaf of its Ruby path
  (`class_ruby_name`); a top-level class keeps its registered name. Both the
  DECLARATION (`cr_emit_class`) and `cr_emitted_class_name` use it, so
  `WebPush::Connections` is declared and referenced as that path.
- `cr_emit_parent`: the emitted parent is the lexical link when its Ruby path
  prefixes the class's, else the longest registered name that does (a compact
  path resolved through a superclass ancestor, `class Invoice::Line` inside
  `Receipt` -> Document::Invoice).
- Every class-index type position now uses `cr_emitted_class_name`
  (`cr_map_type`, obj-array element, `case` arms, `Comparable(T)`, Struct `==`,
  `sp_box_send`, `sp_cmp_user`, `sp_nil_pred`).
- A constant path/read whose leaf is a flattened nested class short-circuits to
  the emitted name (cr_emit_const_path, cr_emit_const_path_text, ConstantRead).
- `include`: a resolved user module is named ABSOLUTELY (`include ::M`), and a
  ConstantPathNode with no parent is the absolute `::X` form.
- A superclass inside a nested declaration is spelled absolutely (`< ::Foo`);
  without it `module G; class Foo < Foo` reopened the class being defined.
- `cr_exception_operand` returns the class's RUBY name when the operand
  resolves to a user class (the nodes carry `Storage__WriteError`, the rescue
  clause and stdlib table need `Storage::WriteError`).
- Pass 2 records the class/module DECLARATION node with each detached body
  statement (`cb_def`): previously every reopening of the same type replayed
  every recorded statement, so `module WebPush; p ...; end` printed once per
  preceding `module WebPush` in the source.

## Traps measured

- Making `cr_emitted_seg` trust only the registered-name prefix broke ordinary
  nested modules whose own name is a bare leaf (`module B; module D; class
  Foo` is `B__D__Foo` with enclosing `D`): two baselined PASSes went
  BUILDFAIL. `cr_emit_parent` now trusts the lexical link first and only falls
  back to the name prefix.
- Reopening a sibling namespace inside a class body is not expressible in
  Crystal (`class Receipt; class Document::Invoice` is Receipt::Document:
  Invoice). That shape is now a named refusal (`compact_path_ancestor_parent`
  stays BUILDFAIL at its next seam) instead of a wrong-path class.

## Result

- `test_compact_class_path_namespace` BUILDFAIL→**PASS**, byte-identical to
  CRuby.
- `test_nested_bundled_name_lexical` REFUSED→**PASS** (same pass).
- Manifest delta: 52 programs (all collision/naming/exception-name users).
  The whole 52-program subset re-ran: 43 PASS / 9 BUILDFAIL, and the ONLY
  status transitions are the two gains above — no PASS regression, no new DIFF.
- `bash scripts/crystal_agent_gate.sh`: green (manifest PASS, inventory PASS at
  32 rows, ledger agree=108 refuse=19 diverge=2).
- Counts at HEAD expected: **PASS 1,626 / DIFF 32 (0 fixable; 0 rows owed) /
  EXITDIFF 2 / BUILDFAIL 267 / REFUSED 7,232** (the driver's full run must
  confirm; the baseline file is not re-baselined from a subset).
