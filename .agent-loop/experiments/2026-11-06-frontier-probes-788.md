# Frontier probes that did not land (iteration 788, 2026-11-06)

Four candidate rungs were measured against their emitted programs this turn;
each needs a parked model, so no source change was made.

## `test_raise_class_value_user_method` — raise with a class VALUE

`k = WidgetError; raise k, "one"` emits `raise(k, "one")` (Crystal's raise
takes one argument). The emitter already translates `raise CONST, msg` and
`raise CONST`; a class-value LOCAL/block-param/argument needs the set of classes
the value may hold (`k`'s single write, the `[GadgetError, WidgetError]` array,
the `fail_with(GadgetError)` call site) to emit a per-class
`if k == C then raise C.new(msg) …`. That candidate-set walk is the parked
class-VALUE model; a per-class arm built without it would mis-handle builtins.

## `test_nilclass_bool_ops_conversions` — the NilClass surface + Rational/Complex

`nil & true` / `nil | 5` / `nil ^ nil` / `nil === 0` / `nil.to_a` / `nil.to_h`
are small, but the program also prints `nil.to_r` as `(0/1)` and `nil.to_c` as
`(0+0i)`; the Crystal backend has no Rational/Complex representation, and a
stand-in class would have to be honestly refused for every non-nil receiver.
The variable form (`x = nil; x.to_a`) also goes through `.not_nil!` today.

## `test_sort_by_with_index_offset` — pair destructure after `with_index`

`s, i = __cr_elem` over `map { [v, i + 1] }` gives both targets the array's
element union. Emitting the generated pair as a Crystal TUPLE would type the
positions, but the with_index chain materializes pairs that other programs
print or store as Ruby Arrays (`Tuple#inspect` differs), so it needs a full
corpus measurement.

## `test_local_read_before_widen` / `test_return_unify_int_vs_pointer`

Both are analyzer-side local/return type widening questions (a local read
ahead of the write that widens it; an explicit `return` contradicting the
tail's value-vs-pointer axis). They need `make test` and analyzer edits, not an
emitter arm.
