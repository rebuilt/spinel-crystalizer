# A fresh builtin-array receiver widened by a push (1 REFUSED→PASS)

Date: 2026-11-05 (iteration 715).

## Frontier item

STATE item (2): the fresh builtin-array receiver's widening — iteration 709
measured it as corpus-neutral alone and blocked at `String#bytes`; this turn
supplies the missing element arm and the multi-argument form.

## Implemented

`cr_fresh_call_push_lift` (next to `cr_lit_push_needs_lift`) returns 0 when no
lift applies, 1 for a plain box-mapping and 2 when the source elements are
Crystal `UInt8` (`String#bytes`) and must be widened to Ruby's Integer first:

* the call must be a fresh-array-returning BUILTIN (`split`, `chars`, `lines`,
  `scan`, `map`, `collect`, `select`, `filter`, `reject`, `sort`, `sort_by`,
  `uniq`, `compact`, `flatten`, `to_a`, `bytes`), with no program-defined method
  of the name;
* its element kind must map, and EVERY pushed argument (splats skipped) must be
  either untypable or a different mapped type;
* the store path then emits `(<call>).map { |e| sp_box(e) }` — or
  `sp_box(e.to_i64)` for `bytes` — before the `tap { sp_store_any }` store.
  Nothing else observes a brand-new array, so widening it is exact.

The earlier version required zero call arguments (so `scan(re)` kept its
`Array(Int64)` by accident) and one pushed argument; both restrictions are gone.
`append` takes the route only on this widening shape, as before.

## Result

`test_push_onto_fresh_typed_array` REFUSED→**PASS**, byte-identical to CRuby
(`String#split/#bytes/#map` results pushed/appended with foreign elements,
`scan(...) << 99`, multi-argument `push(:s, 3)`). Manifest delta: 2 programs (the
gain plus `test_concat_value_unheld_receiver`, whose emission changed without a
status move and re-ran BUILDFAIL). Targeted 4-program run: the gain, the two
push-lift programs holding, no regressions, no new DIFF.

Gate: the full `crystal_agent_gate.sh` at `JOBS=12`.
