# A member read on a `SpValue | Nil` call answer (iteration 927)

Item: `test/implicit_alloc_site_cache_helper_specialization` (BUILDFAIL singleton).

## Symptom

```
Error: undefined method 'name' for Nil (compile-time type is (SpValue | Nil))
  puts(store_a.find_by_id(2_i64).name())
```

The emitted call chain is

```
RecordCache#find_by_id : `return record` (an element of `@records : Array(SpValue)`)
                         or the tail `nil`
AStore#find_by_id      : tail `@cache.find_by_id(id)` (the same `SpValue | Nil`)
```

so Crystal types the answer `SpValue | Nil`, while the emitter spelled the
member read `.name()` as if the receiver were the concrete `RowA`. CRuby
answers the member for a present id and raises
`NoMethodError: undefined method 'name' for nil` on a miss.

## Measured shapes

Hand patch of the emitted program, measured byte-identical to CRuby:

```
puts((begin; __spbn4 = store_a.find_by_id(2_i64);
       __spbn4.nil? ? raise NoMethodError.new("undefined method 'name' for nil")
                    : sp_send_any(__spbn4.not_nil!, "name"); end))
```

`sp_send_any` reaches `SpBox#sp_send` -> `sp_box_send(SpBox(RowA), "name", …)`,
whose per-class arm answers `sp_box(v.val.name())`; `puts` renders it through
`SpValue#to_s`. A miss probe (`rescue => e; puts e.class; puts e.message`)
prints `NoMethodError` / `undefined method 'name' for nil`, matching CRuby
(CRuby needs `rescue => e` here: rescuing `NoMethodError` by name is a named
refusal in this backend).

## Pre-pass trap (measured, reverted, then corrected)

The first version reused `cr_returns_spvalue` as the "value path" test. That
helper answers an EMISSION-time question: `cr_recv_boxed` counts a pinned
CONTAINER read and a poly-array PARAMETER read as SpValues, because at
emission time those pins exist and the read is spelled concretely. At
pre-pass time it claimed `def ai(x); x; end` (a poly-array parameter), so
`ai([1,2,3]).sum(0.0)` was emitted through `sp_send_any`. A 13-program subset
run caught FOUR baselined PASSes going BUILDFAIL:

```
test_array_sum_float_init, test_empty_array_const,
test_hash_one_class_values_bounds, test_ivar_lazy_init_push_via_inherited_getter
```

The corrected pre-pass asks only element shapes (`cr_value_boxed_pre`): an
index read of a pinned container, a getter over a boxed ivar, a callee in
`returns_boxed`/`returns_boxed_nil`, or a single-write local whose value is one
of those and whose analyzer type stayed POLY/unknown (the write arm's
`poly_elems` rule).

## Result

`cr_scan_returns_boxed_nil` registers a scope whose every return path is an
element or a bare nil (fixpoint, so a method returning through such a call
registers too). The `cr_emit_call_special` arm claims a 0-argument call on a
call answered that way (excluding the identity/predicate names the other boxed
arms already handle) and emits the nil-checked `sp_send_any`.

Manifest delta exactly 6 programs, all re-run through the corpus harness:
`test/implicit_alloc_site_cache_helper_specialization` BUILDFAIL->PASS and
five baselined PASSes held (`test_empty_array_index_store_object`,
`test_hash_one_class_values_bounds`, `test_implicit_alloc_site_escape_layout`,
`test_implicit_alloc_site_holder_shared_method`,
`test_implicit_alloc_site_store_specialization`); five of those six now emit
the new arm's shape and still answer CRuby byte-identically. 0 regressions.
