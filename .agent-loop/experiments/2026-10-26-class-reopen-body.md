# 2026-10-26 — reopened classes emit their own body

- Date: 2026-10-26 (driver iteration 20 / loop 61)
- Item: the survey's `undefined method 'transaction' for NS::Base.class` cluster
  (2 programs), traced to a class-reopening emission bug.
- Probe: `test_nullable_poly_hash_arg_unbox` (the queued `String#+` remainder)
  was rejected first — its receiver is an untyped method parameter
  (`def act(n); n + 100; end` called with an `Int64 | String` argument), so the
  analyzer gives no String kind to key the rewrite on and the callee scope is
  `NULL` in the generic argument path. That needs the poly-arithmetic seam, not
  a cheap rewrite; left for a later rung.

## Bug

`module NS; class Base; def self.transaction; ...; end; end; end` written as a
REOPENING (a second `module NS; class Base` block) emitted the FIRST body again:

```crystal
module NS
class Base
def self.ping()   # the first body, again
  "ping"
end
end
end
...
puts(NS::Base.transaction() do ... end)   # undefined method 'transaction'
```

The analyzer keeps one `ClassInfo` per class, whose `def_node` is the FIRST
ClassNode; `cr_emit_class` always walked `ci->def_node`'s body, so every
reopening re-emitted the first body and the methods added later were dropped.

## Change

`cr_emit_class` gained the node being emitted (`node`; `-1` for the Struct
`ConstantWrite` path) and computes its body-walk node as
`cdef = node >= 0 ? node : ci->def_node`. Pass 1 already calls it once per
top-level ClassNode/ModuleNode, and the nested-class recursion passes the nested
node, so each reopening now emits its own body. Class-wide pieces (ivars,
readers/writers, synthesized initialize, box helpers) are unchanged and still
come from the `ClassInfo`.

## Result

All 8 changed programs were BUILDFAIL; re-run:

```
test_class_reopen_replaces_methods   BUILDFAIL -> PASS
test_module_nested_reopen_yield      BUILDFAIL -> PASS
test_module_reopen_cmeth_redefine    BUILDFAIL -> PASS
test_yield_into_local_divergent      BUILDFAIL -> PASS
test_cvar_in_reopened_module         BUILDFAIL -> REFUSED
test_nested_module_singleton_name    BUILDFAIL -> REFUSED
test_compact_path_object_parent      BUILDFAIL (unchanged)
test_const_lookup_ancestors_on_collision BUILDFAIL (unchanged)
```

Manifest: 8 programs changed; 1,338 → 1,336 emitted, 6,601 → 6,603 refused.
Expected corpus: **PASS 902, DIFF 72, BUILDFAIL 360, REFUSED 6,603**.
