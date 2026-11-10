# 2026-11-10 — a type declared at a path outside its lexical body

Item: M3, iteration 860. Frontier: the two remaining `undefined constant`
programs of the survey.

## Measured shape

```ruby
module Shop
  class Object::Receipt   # Ruby: top-level Receipt
    def total = "top receipt"
  end
end
```
and
```ruby
Point = Class.new
module Geo
  class Point::Marker    # Ruby: a class under Point
    def call = "point marker"
  end
end
```

The emitter's nested-type branch emitted both declarations inside the lexical
body (`module Shop; class Receipt`, `module Geo; class Marker`), while the
analyzer registers them at their own paths (`Receipt`, `Point::Marker` — the
`sp_box` overload the emitter itself writes spells `Point::Marker`). Uses
therefore named a type no declaration had created.

Two measured Crystal facts (probes):
- `class ::Receipt … end` written inside `module Shop` defines the TOP-LEVEL
  Receipt;
- `class ::Point::Marker … end` written inside `module Geo` defines the class
  under Point (Point already declared).

Also measured: during the nested emission `g->cur_class` is -1 (so the old
`curname` comparison was empty and the wrapper never opened the parent).

## Change

`cr_emit_class` now knows the type it is writing (`self_ci`). A nested
declaration whose emitted full name is NOT under that type's name (the lexical
child case keeps the old relative form) is emitted with `abs_class_decl`, which
writes the ABSOLUTE header `class ::<full emitted name>` and then the body
unchanged.

## Result

- `test_compact_path_object_parent` BUILDFAIL→**PASS**
- `test_compact_path_class_new_parent` BUILDFAIL→**PASS**
- `test_compact_path_ancestor_parent` BUILDFAIL→**PASS** (same shape: a compact
  path whose parent is an ancestor/sibling of the lexical body)
- `test_compact_class_path_same_leaf` held its BUILDFAIL (its next seam is a
  same-leaf compact path).

Manifest delta is exactly those 4 programs, all re-run through the corpus
harness with no PASS regression and no new DIFF.

Counts at HEAD: PASS **1,778**, DIFF 32, EXITDIFF 2, BUILDFAIL **191**, REFUSED
**7,156** (9,159 programs).
