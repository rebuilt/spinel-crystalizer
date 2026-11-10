# A fresh array that a foreign element joins becomes the boxed carrier

Iteration 879's frontier item: the "fresh-array widening family" for
`concat`/`insert`/`push`/`unshift`, headed by
`test/concat_value_unheld_receiver` (still a BUILDFAIL after the 1,797 run).

## Hypothesis

Every receiver in that program is a FRESH array — an array literal, or a call
whose value is a new Array (`strs()` = `def strs = ["s"]`, `K.make()`,
`"a b".split`, `[3,1].sort`, `(1..3).to_a`, `[1.5].map { }`). Ruby's arrays are
heterogeneous: `[1].concat(["s"])` answers the receiver with both elements. The
emitter had two partial mechanisms and one gap:

* a literal receiver whose argument is `nil`-able widens to `of T?`
  (`([1] of Int64?).concat([1, nil])`), which is exact only when the argument's
  element kind is the receiver's own;
* a fresh non-empty literal pushed a foreign element is lifted to `of SpValue`;
* a fresh BUILTIN call (`split`/`map`/`sort`/`to_a`/…) has the same lift for
  push/`<<`;
* a method-valued receiver, a class-method-valued receiver, `concat` on a
  builtin call, and `insert` had nothing — so the program stopped at its first
  line: `(["q"] of String?).concat([1, 2])`, whose argument is
  `Pointer(Int64)` where the widened receiver needs `Pointer(String | Nil)`.

## Measured facts

`/tmp/exp/widen/p1.rb` and the target, emitted before the change:

```
p(((["q"] of String?).concat([1_i64, 2_i64])))   # wrong: widens to String?
p(strs().concat([1_i64]))                        # Pointer(String) <- Int64
p(flts().tap { |__spz0| sp_store_any(__spz0, 1_i64); })  # no overload
p(sp_store_insert_any([1_i64], 0_i64, "s"))      # no overload
```

`Pointer(T)#copy_from` is exactly typed, so no `of T?` spelling can copy a
foreign element in. Crystal's `Array(T)#concat(b : Array(T))` has no widening
form, and `sp_store_any` has only `(Array(SpValue), x)` and `(Array(T), x : T)`.

`held()` (`a = [1]; a`) already worked because the local `a` is pinned to
`Array(SpValue)` by the widening pre-pass — only the receivers with no local to
widen were left.

## Design (landed)

A gated prelude helper family (`uses_widen_boxed`) computes the boxed copy of a
value nothing else holds:

```crystal
def sp_boxed_arr(a : Array(SpValue)) : Array(SpValue)      # identity
def sp_boxed_arr(a : Array(T)) : Array(SpValue) forall T   # box each element
def sp_boxed_arr(a : Array(UInt8)) : Array(SpValue)        # bytes are Integers
def sp_concat_boxed(a, b) / sp_concat_boxed_n(a, *args)
def sp_push_boxed(a, x) / sp_unshift_boxed(a, x) / sp_insert_boxed(a, i, x)
```

The emitter-side facts:

* `cr_recv_is_fresh_array()` — an array literal, a builtin that answers a fresh
  array (`split`, `map`, `sort`, `to_a`, `values`, …), or a user/class method
  whose whole body is one array literal (`cr_call_body_literal_array`, which
  resolves a `def self.make` receiver the way `cr_call_literal_array` cannot).
  An element read (`a[0]`) and a user method that may answer a SHARED array are
  not fresh and keep their old spelling.
* `cr_arr_elem_token()` / `cr_scalar_elem_token()` — the element kind
  ("Int64"/"Float64"/"String"/"Symbol"/"Bool"/"Nil", "MIXED" for a literal whose
  elements disagree), so "foreign" is a token comparison rather than Crystal's
  type spellings.
* The widening arms fire only when the tokens differ; the `of T?` literal arm
  keeps `nil`-of-the-same-kind, which it spells exactly.

`insert` is restricted to a NON-NEGATIVE literal index, where Ruby's and
Crystal's insertion points agree (`insert(-1, x)` differs: Ruby appends).
A block-bearing receiver is parenthesised inside the helper argument, or its
`do` block binds to the helper (`sp_push_boxed(([1.5].map { }), 1)`).

One follow-up was needed for line 15: `flts.concat([2]).map(&:class)` answers
`[Float, Integer]`, but the elements are SpValues now. The `.class` arm's boxed
case is keyed on a boxed RECEIVER, and a block parameter over a boxed array is
statically unknown, so `cr_in_block_of_widen_boxed()` walks the parent chain to
the enclosing block, takes the iterator call's receiver and asks
`cr_call_widen_boxed()`; the read then goes through `sp_class_of_boxed`.

## Result

`test/concat_value_unheld_receiver` BUILDFAIL→**PASS**, byte-identical to
CRuby (28 lines, including `[1.5, 1]`, `[1, nil, "x"]`, `[1, 2, "s"]`,
`[1, 3, nil, "x"]`, `[Float, Integer]`).

Manifest delta is exactly 3 programs: the target and two baselined PASSes
(`test_push_onto_fresh_typed_array`, `test_typed_array_concat_poly_arg`), both
re-run through the corpus harness and still PASS. The first version broke
`test_push_onto_fresh_typed_array`: `"ab".bytes << "z"` reached
`sp_boxed_arr(Array(UInt8))`, whose element has no exact `sp_box` overload
(UInt8 casts to both Int64 and Float64) — hence the explicit UInt8 arm.

Counts at HEAD: PASS **1,798** / DIFF 32 / BUILDFAIL **175** / REFUSED 7,152.
