# `test_nil_narrowing_flag_window` — the gap model on an ALIASED local

Date: 2026-11-10 (iteration 7 of this driver's loop; iteration 887 of the loop)
Item: the nil-extension element model, entered from
`test_nil_narrowing_flag_window` (`b[5] = 9` past an array literal's length).

## Program shape

```ruby
def slice_alias
  a = [1, 2, 3]
  b = a.each_slice(2) { |s| }   # Ruby answers `a` ITSELF
  b[5] = 9                      # grows `a`, padding 3 and 4 with nil
  # ... then a[0..5].is_a?(Integer)
end
```

Expected `[true, true, true, false, false, true]`; the backend printed
`[true, true, true]`.

## Measurement

```sh
bin/spinel --target crystal test/nil_narrowing_flag_window.rb -S
# a = [1_i64, 2_i64, 3_i64]
# b = sp_nilable(a.tap { |__cr_ret0| __cr_ret0.each_slice(2_i64) do … end })
# sp_arr_gap_store(b, 5_i64, 9_i64)
```

The emitter already modelled Ruby's "a block iterator answers its receiver"
(`a.tap { … }`), but `sp_nilable(a)` is `a.map { … }` — a COPY. So `b` was a
fresh `Array(Int64?)` and the gap store grew the copy while `a` kept its three
elements.

Hand-patch (before any source change):

```crystal
a = ([1_i64, 2_i64, 3_i64] of Int64?)
b = a.tap { |__cr_ret0| __cr_ret0.each_slice(2_i64) do … end }
sp_arr_gap_store(b, 5_i64, 9_i64)
```

prints the expected six booleans — so the WIDENED ROOT plus the identity
spelling is the model; no new runtime helper is needed.

## Landed

1. `cr_scan_gap_arrays` follows an alias: when the local's only write is a
   SELF-RETURNING iterator call (`cr_iter_returns_self`) with a block over a
   local whose own only write is an array literal, the ROOT is the one pinned
   for the widened element type (its literal decides `T?`) and the alias is
   pinned into `gap_arrays` (so its store takes `sp_arr_gap_store`) and into
   the new `gap_aliases` set, which keeps its DECLARATION the plain identity
   spelling instead of the `sp_nilable` copy. The hole is proven on the name the
   program writes (`b[5] = 9`), while the literal's length comes from the root.
2. `cr_gap_read_ok` gained two arm families so a widened local's reads are
   admissible: a read that is the RECEIVER of a self-returning iterator with a
   block is the array itself, and a read the receiver of an ARRAY query
   (`size`/`length`/`empty?`) or a nil PREDICATE (`is_a?`/`kind_of?`/
   `instance_of?`/`nil?`) tolerates nil by definition; a gap-widened local's
   ELEMENT read (`a[i]`) recurses into the `[]` call's own consumption.

## Trap measured and corrected

The first version generalised the existing ivar element-read arm
(`NK_InstanceVariableReadNode`) to local reads as well. That arm RETURNS the
recursion's answer, so it intercepted `a[1] == nil` before the comparison arm
below it and turned the baselined PASS `test_user_eq_on_nil_slot` (PASS →
REFUSED: "an Array store past the end … whose reads cannot carry the nil") — the
ivar arm is deliberately exhaustive for ivars, while a local read must still
reach the later arms. The local form therefore only ADDS an acceptance
(`if (recurse) return 1;`) and falls through otherwise. After the fix the only
manifest change in the whole corpus is the target itself.

## Validation

Manifest delta: exactly `test_nil_narrowing_flag_window` (2,009 emitted / 7,150
refused, unchanged totals). A 5-program gap-model subset — the target,
`test_user_eq_on_nil_slot`, `test_or_default_never_nil`,
`test_array_literal_range_past_end`, `test_massign_underfill_nil` — reports five
PASS, so the target goes DIFF→PASS with no regression. Gate green
(`JOBS=12`; manifest PASS, inventory PASS at 32 rows, ledger agree=109
refuse=18 diverge=2).
