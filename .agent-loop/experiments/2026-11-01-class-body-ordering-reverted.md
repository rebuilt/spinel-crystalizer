# Class-body statements at their source position — measured and reverted

Date: 2026-11-01 (iteration 470). Frontier: the class-body ordering rung
(158 sole-obstacle programs, iteration 469).

## Question

Ruby runs a class body's statements at definition time, in source order:

```ruby
puts "before"
class Foo
  puts "in body"
  def x = 1
end
puts "after"
```

The emitter hoists every type into Pass 1 and refuses any class-body statement
that is not a declaration, because emitting it there would reorder the output.

## Prototype (reverted)

Split the two phases: Pass 1 records such statements (`cr_detach_add`, a
per-class node list) instead of refusing them, and Pass 2 — walking the
top-level statement stream — emits them at the class statement's own position
inside a reopening of the type (`class Foo` … `end`). The probe above then
prints `before / in body / after`, exactly CRuby, and Crystal accepts arbitrary
expressions in a class body (probed).

Manifest delta: 9 programs. Targeted run:

```
test_body_local_invented_name_spelling      REFUSED -> PASS
test_eval_with_method_block                 REFUSED -> PASS
test_global_read_by_class_body_call         REFUSED -> PASS
test_include_late_shadow_super_arity        REFUSED -> PASS
test_reader_over_inherited_def_reopened     REFUSED -> PASS
test_const_hash_seed_widened_by_store       REFUSED -> BUILDFAIL
test_include_after_call                     REFUSED -> DIFF
test_include_after_call_in_method           REFUSED -> DIFF
test_method_version_poly_class              REFUSED -> DIFF
```

Five gains, but four degradations — including three NEW DIFFs, which the
contract does not allow from an emission change.

## Why it degrades

The analyzer resolves `include` and method VERSIONING ahead of emission (the
include's methods are transplanted; a redefinition takes over the earlier
body). Those decisions assume the whole body is processed as a unit, exactly as
the old refusal did. Running the statements later, at their source position,
observes a different `include` timing (`test_include_after_call*` DIFFs) and a
different method version (`test_method_version_poly_class`: `"kitten1"` vs
`"kitten2"` — Ruby's `method`/reopening order). `test_const_hash_seed_widened_by_store`
is a build error.

## Conclusion

Reverted; no source change, no PASS move. The rung is real (5 direct gains, and
158 sole-obstacle programs behind it) but it needs the analyzer to become
order-aware for `include` and method versioning — not an emitter-only change.
The next attempt should measure `test_method_version_poly_class` and
`test_include_after_call` against an analyzer change (the include transplant
carrying its source position, and the method-version table keyed on the
reopening order) before touching the emitter again.
