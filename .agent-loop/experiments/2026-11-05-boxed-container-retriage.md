# Boxed-container / append / DIFF rungs re-measured (no source change)

Date: 2026-11-05 (iteration 707).

The frontier's remaining bounded candidates were re-measured at HEAD
(`2eae9fc8d`). Nothing landed this turn because every candidate either needs a
larger rung or would have landed a regression/exposure.

## 1. Container element pushed into an empty array (iteration 705's reverted rung)

Re-applied the widening (`rows = []; rows << {…}` → `Array(SpValue)` when the
pushed element kind is a Hash/Array) and measured all twelve changed programs.
Net: **1 REFUSED→PASS** (`test_empty_array_push_container_elem`) but **ten
REFUSED→BUILDFAIL** exposures and one REFUSED→DIFF. The ten first errors are ten
DIFFERENT seams — `undefined method 'number'/'n'/'fetch'/'[]?' for SpValue`
(the boxed-element method surface / `sp_send`), `collect!` on
`Array(Array(Int64))`, `peek` on a Hash iterator, `merge` on a union,
`sp_str_mul` with Int64, a nilable index into `Array(SpValue)`, `permutation`,
and a `(Hash|Symbol)` receiver. No single fix; the widening must not land until
the boxed-element dispatch does. Reverted.

## 2. `String#*` error text (`test_string_multiply_overflow`)

CRuby 4.0.6 raises **NoMemoryError** for `"x" * (1 << 60)` (the text says
"string size too big" only on overflow), and its `"x" * -1` text is
`negative argument` where Crystal's is `Negative argument`. The emitted program
currently catches Crystal's ArgumentError and continues, so the row is a
structural `error-message-text` DIFF; matching CRuby would need a memory-model
approximation, so the deliberate difference stands.

## 3. `test_time_in_container_accessors` and other singletons

`a001[0].tv_sec` misses the TY_TIME alias because `a001` types as
`poly_array` (rbs `Array[untyped]`) even though its emitted Crystal type is
`Array(Time)`; the program also needs `Time#to_r` (a Rational, which the backend
does not model). `test_boxed_dir_inspect`'s `d.no_such_method` needs Ruby's
NoMethodError on a native `Dir`, but gating that needs a complete Dir method
allowlist (the builtin arity table covers only the class methods, not
`read`/`rewind`/`path`/`each`). `test_string_array_uplus_param` needs `+s`
identity on mutable Strings; `test_nested_while_shared_header` needs the parked
nil-extension gap store; `test_subjectless_when_truthiness`'s neighbours
(`test_boxed_file_printf`) need either a runtime printf or a union-receiver
NoMethodError dispatch.

## 4. Next bounded candidate (recorded with its evidence)

`test_const_path_array_push_widens` (`H::L = ["a"]; H::L << 64; H::L << 2.5`)
emits `L = ["a"]` and `sp_store_any(H::L, 64)` with `Array(String)` — the
CONSTANT counterpart of iteration 703's fresh-literal lift. The fix is a
program-wide scan keyed on the constant's qualified path (the literal-lift
predicate already exists) that boxes the constant's literal when any pushed
element is foreign. Not attempted this turn.

Gate: green at HEAD with no source change.
