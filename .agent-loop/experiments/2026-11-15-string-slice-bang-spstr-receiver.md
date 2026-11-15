# 2026-11-15 — String#slice! on the mutable SpStr receiver (iteration 8)

## The handoff's premise, measured

`## NEXT` said the name is "simply absent from `cr_spstr_mutator` and from
`SpStr`" and that `cr_read_is_spstr`/`cr_value_is_spstr` already answer every
receiver. Both halves were wrong, in a way that decided the emission:

```
s = String.new("abc")   →  s.slice!(1, 0)     already emitted (TY_STRBUF)
s = +"abc"              →  s.slice!(1, 0)     already emitted
d = "abc".dup           →  d.slice!(1, 0)     REFUSED
class K; def initialize = @s = +"abc"; def go = @s.slice!(1, 0); end   REFUSED
```

`slice!` has its OWN arm and its own gated helpers (`sp_str_slice_bang2/_i/_s/_r`,
iteration 741-era, `uses_str_slice_bang`); it never went through
`cr_spstr_mutator` or `SpStr`. What was missing was the RECEIVER PREDICATE:

* `d = "abc".dup` is emitted as `SpStr.new("abc")` only when the local passes
  `cr_local_mutated_string`, whose mutator name list did not contain `slice!`
  — so the name never reached `spstr_locals` and no predicate answered it.
* the ivar slot `@s : String | SpStr` is answered by `cr_ivar_slot_is_spstr_only`,
  which the arm did not ask, and the helpers took `s : SpStr` alone, so even a
  positive answer would not have compiled.

## The second, bigger discovery: the arm answered the WRONG nil

The shipped arm appended `.not_nil!` unless `nil_ok` was set. Ruby's `slice!`
answers **nil for a slice outside the String**, so every out-of-range row raised
`NilAssertionError`:

```
s = String.new("abc"); r = s.slice!(4, 0); p r   →  emitted
      r = sp_str_slice_bang2(s, 4_i64, 0_i64).not_nil!     NilAssertionError
      CRuby: nil
```

No corpus program had asked (the two emitted users, `test_string_slice_bang_value`
and `test_issue_3084`, never miss), so it was latent. Removing the assertion is
the correct emission and exposed the nil-flow rung underneath:

1. `show("4, 0", r, s)` — Crystal types `r` `String | Nil` (the helper is
   `String?`) while the analyzer typed the call a String, so `show`'s parameter
   was annotated `String` and the call would not compile.
2. `cr_arg_needs_nn` did not help: its rule is "assert at the call", which is
   the WRONG answer here — Ruby passes the nil and prints it.

The rule that does answer it already exists in `cr_scan_nil_default_params`:
**a parameter whose body only RENDERS the value takes the nilable annotation; a
body that uses it as a real receiver keeps the definite type and the assertion at
the call.** So `cr_scan_nilable_params` now also treats a `slice!`-shaped
argument (the call, or a local every write of which is such a call) as a nil
source under exactly that split, and `cr_arg_needs_nn` asserts only for the
receiver-using body.

`string_slice_bang_empty` proves the split: `show`'s body is `p([label, r, s])`,
so the parameter became `r : String?` and the out-of-range rows print nil.

## Third discovery: an un-translated `slice!` emitted a call Crystal has neither

With the refusals lifted, `test_string_slice_bang_empty` went REFUSED → **BUILDFAIL**:
`b.slice!((3_i64..))` (receiver `b = ["abc".dup, 1][0]`, an analyzer POLY whose
emitted value is a plain String) fell through to the generic path and emitted
`b.slice!(...)` — Crystal defines no `slice!` on String **or** Array, so the
program cannot compile. A build error is not an honest refusal, so the arms are
closed with a named refusal for every `slice!` shape no arm translates. That
also converted `test_float_range_index_boxed` (BUILDFAIL, parked) into an honest
REFUSED naming the same line.

## Result

Manifest delta: exactly **4** programs out of 9,159 (2,128 emitted / 7,031
refused, unchanged totals — one program gained emission, one lost it to the named
refusal):

| program | before | after |
| --- | --- | --- |
| `test_string_slice_bang_value_rooted` | REFUSED | **PASS** (byte-identical) |
| `test_issue_3084` | PASS | PASS (re-emitted) |
| `test_string_slice_bang_value` | PASS | PASS (re-emitted) |
| `test_float_range_index_boxed` | BUILDFAIL | REFUSED (named) |

`test_array_slice_bang` and
`test_yield_receiver_builtin_star_plusat_prepend_slice_bang` (the Array and
poly-`sp_slice_bang_any` users) are untouched in the manifest and re-ran PASS.

## Left refused by name, with its real blocker

* `test_string_slice_bang_empty` — `b.slice!((3..))`: the receiver is an
  analyzer POLY whose emitted value is a String **copied out of an array
  literal**; Ruby mutates the array's element in place. That is the parked
  mutable-ELEMENT / immutable-String mutator model, not a dispatch gap.
* `test_slice_bang_boxed_index_range` (9→12 named sites) — `Array#slice!` with a
  BOXED index (Float | Range | Integer from a method tail). Needs a run-time
  `is_a?(Range)` dispatch plus Ruby's `to_int` coercion; it is the same parked
  `test_float_range_index_boxed` shape, and its array-store half needs the
  boxed-container model.
* `test_cycle_slice_delete_at_join_recv_hold`,
  `test_shift_slice_values_at_recv_root` (1→2 each) — `Array#slice!(i)` (single
  index) and `Array#slice!((a..b))` with the Range behind parentheses on a
  CALL receiver. Both are Array work, not the SpStr receiver.
* `test_string_slice_bang_two_arg_nonvar_recv` (3) — a FROZEN LITERAL and a
  ternary between literals: `cr_str_fresh_value` does not claim them, so the
  FrozenError answer has no receiver to run on.
* `test_string_slice_bang_many_bindings`, `test_string_regexp_group_index` —
  Regexp/String-keyed `slice!`, as the handoff said.
