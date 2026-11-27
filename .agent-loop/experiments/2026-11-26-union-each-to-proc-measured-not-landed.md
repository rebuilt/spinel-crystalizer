# 2026-11-26 — union `each` / `to_proc` (measured, NOT landed: the tree was restored)

Recorded so the measurement is not lost and so nobody re-derives it. This was
this turn's *first* item; a full implementation was written, built, measured and
passed the whole gate, and then the sandbox restored the working tree to the
earlier in-flight state (the same hazard `STATE.md` records at iterations 92–94
and twice earlier this week). **Nothing of it is in the tree at HEAD** — there is
no `sp_each_union`, no `sp_elem_iter`, no `uses_each_union` gate. Its gain would
have been +1 PASS (`test_symbol_to_proc_lift`, BUILDFAIL→PASS, manifest delta
exactly 2 programs, `test_hash_each_store_beside_appending_aset` re-emitting and
holding PASS).

## The obstacle

`x = ["a", 1][0]` is a boxed `SpValue`; `x.each { … }` reaches `sp_send_any`,
whose arms answer Ruby's `NoMethodError` for everything but a String / Hash /
Struct / program class, because the boxed carrier's `Raw` union has no `Array`
member — so the Array element is never reached:

```
[{a: 1}, [1, 2]][0].each { |v| puts v }   # Crystal: NoMethodError.  Ruby: 1 2
[{a: 1}, [1, 2]][0].to_proc.call          # Ruby: the pairs;  Crystal: raises
```

## Two spellings that do NOT work (both measured)

1. `case v.raw when Array` inside `sp_send_any` — dead: `SpValue::Raw` is
   `Union(Int64, Float64, Bool, Char, String, Symbol, SpStr, SpBox,
   Array(SpValue), Hash(SpValue, SpValue))`, and the boxed carrier cannot hold a
   plain `Array`, so the arm never fires while its catch-all still has to type
   check with `&blk`.
2. An inline `case recv when Array(T) … else recv.each(&blk) end` — for the
   `[{…}, [1, 2]]` shape the **else arm type checks** (Crystal's `Hash` has an
   `each(&)`), so the wrong member answers and the program prints the Hash pairs
   where Ruby prints `1 2`. An `else` arm that must raise is impossible once
   Crystal can call the method on the whole union.

## The shape that worked

Decide from the **element type of the array literal the local is bound from**,
not from the receiver's spelling:

- `sp_lit_elem_tokens` — the *emitted* token of every literal/constant-read
  element (through a one-write local). It is exactly what `sp_send_any`'s
  element cast already uses, so a new element-token helper keeps one definition.
- `sp_elem_is_user_class` — an upper-case-initial bare name or `::`-path that is
  a program class (so `Struct`, emitted builtins like `String`, and `Int64` /
  `Float64` are excluded: their own `each` / `to_proc` is the right answer).
- **every** element a user class → intercept nothing; the receiver's own method
  answers for every member. This is what keeps the two baselined PASSes
  `test_symbol_to_proc_array_element` and `test_symbol_to_proc_user_object`
  working — and why a *receiver*-shaped gate (`sp_boxed_arr_lit_ty`, literal
  only) was wrong: it fired for `[Obj.new, 1][0]` and replaced the object's own
  `each` with a raise. A `uses_send_elem_cast` tag then re-arms the old
  `sp_send_any` cast exactly where it applied before (the tag must also be set by
  `sp_note_send_elem_cast`, which is what registers the cast in the first place).
- otherwise → `sp_each_union(<expr>, [T, …]) { … }`, with
  `sp_elem_iter(a : Array(T), i, &blk)` + `sp_each_union` + `sp_to_proc_union`:
  try the literal member first, then — only when the literal has another member —
  an `is_a?(Array(T))` test that iterates the boxed array, auto-splatting a
  one-parameter block over an element (`blk.call(x) if x.is_a?(Array(T));
  blk.call(x)`), and raise Ruby's `undefined method 'X' for an instance of
  <class>` when no member answers. Gated on the local-single-write-literal-read
  receiver, name in `each`/`to_proc`, `has_block`, no `unsafe_call`, no program
  method of that name.

Measured: subset {symbol_to_proc_lift, hash_each_store_beside_appending_aset,
symbol_to_proc_array_element, symbol_to_proc_user_object} → **PASS 3 /
BUILDFAIL 1** at HEAD, **PASS 4** with the change; the target's emitted `.cr`
built and ran byte-identical to CRuby (`pass 4`, 14 lines); manifest delta
exactly the 2 named programs.

## If it is picked up again

Put the gate on the element tokens, keep `sp_send_elem_cast` shared, and re-run
those four programs plus `test_union_iterable_family` (the `map`/`select`
Enumerable passthrough is a separate arm — it stayed BUILDFAIL, at its own next
seam, before and after).
