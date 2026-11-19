# 2026-11-19 — the mutator on a reader of a POLY receiver (phase n5f)

`test/string_index_assign_through_reader.rb:36`
(`[P.new, Q.new].each { |o| o.label[0] = "T"; p o.label }`) is the last line of
that program and the only one still refused:

    spinel: cannot translate: method '[]=' on a String is not available
    (Crystal's String is immutable and has no []=)

`test/string_append_boxed_reader_mutation`-shaped `<<` refuses the same way
(`uni7.rb` below). The handoff framed the gap as the parked **union MEMBER
LIST** (one `case` arm per member). The first probe disproves that framing.

## Probe 1 — what does the emitter already spell for a poly receiver?

`uni6.rb`: the same program with the mutator dropped (`... each { |o| p o.label }`).
It is REFUSED by nothing and emits

```crystal
[P.new(), Q.new()].each() do |__cr_elem0|
  o = __cr_elem0
  p(o.label())
end
```

The array literal is the NATIVE Crystal array, so `o` is Crystal's own
`P | Q`, and `o.label()` is a plain call that resolves on the union. Builds,
answers `"one"` / `"two"` = CRuby. **No per-member `case` is needed for a
method call on this union** — Crystal does the dispatch.

## Probe 2 — is the mutator call well-typed on that union?

`uni3p.cr`: `uni3.cr`'s real emission, hand-patched so the statement is
`sp_mut_aset(o.label(), 0_i64, "T")` (both classes declared, `label` answering
`String | SpStr`, i.e. exactly what iteration n5d put on the helper):

    $ crystal build --release -o uni3p.bin uni3p.cr && ./uni3p.bin
    "Tne"
    "Two"          # == `ruby uni3.rb`

So the gap is NOT the helper and NOT the union. It is one static question the
emitter never asks: *what is the emitted CRYSTAL type of `o.label()`?* For the
definite receiver (`o = P.new`) `cr_call_returns_spstr_ivar` answers it from
`ty_object_class(comp_ntype(recv))`; for a POLY receiver
`ty_is_object(rt)` is false, so the answer is "unknown", the mutator arm falls
through to the named refusal, and `[]=`/`<<` both refuse.

## Conclusion (what lands)

An emitter predicate for the poly shape — `cr_poly_recv_call_is_spstr` — and
the mutator arms that consult it. The predicate cannot enumerate the union's
members, so it asks the weaker, program-wide question, and is honest only under
every guard:

- the receiver's analyzer type is POLY (the definite object case is answered by
  `cr_call_returns_spstr_ivar`), the call is zero-argument and blockless, and
  neither the receiver nor the call is emitted as a boxed `SpValue`
  (`cr_node_is_spvalue`) — a boxed receiver dispatches through `sp_box_send`
  and answers `SpValue`, which no mutator helper takes;
- the call's analyzer type is a String kind (`TY_STRING`/`TY_STRBUF`): the
  analyzer collapses a union of a String and a non-String to POLY, so this is
  what says the union has no non-String arm;
- **no builtin class answers the name** (`builtin_instance_name_known`) —
  a builtin arm of the union would answer a plain String and the helper's
  raise arm would be reached;
- every program class that answers the name — its own `attr_reader`/
  `attr_accessor` entry or its own zero-parameter method whose whole body is
  one ivar read — reads an ivar whose EVERY write in the class chain is a
  mutable String. That is the fact `cr_ivar_slot_is_spstr_only` already uses
  for the same purpose ("the String arm is unreachable, which is what lets a
  read of the slot take an in-place mutator"), factored out as
  `cr_class_ivar_only_spstr(g, cid, iv)` so both callers share it. Without
  it, a slot written `@label = "plain"` beside `@label = +"two"` would reach
  the helper's raise arm where Ruby mutates.

Arms: the `[]=` refusal keeps its `!cr_value_is_spstr` form and gains the new
predicate (so the store routes to `sp_mut_aset` for the integer, `(start,len)`,
String and Range shapes — all four carry a `String | SpStr` arm since n5d), and
the one-argument `<<` gains `sp_str_shovel` (its `String | SpStr` arm at
`crystal_runtime.h:582`) on the same predicate.

## Buckets this does NOT touch (measured, so the next turn does not re-measure)

The 45 sole-obstacle immutable-String mutator programs in run
`20261119-094104` split as: a block parameter over an array of Strings
(`$strings[0] << "!"`, `names.each { |s| s << "?" }`) — the parked
element-handle model; a plain-String local bound from a call (`result = ENV.store`,
`s = o.to_s`) — the value model; a parameter (`byref_string_param_instance_method`)
— the parked byref divergence. Only the reader-of-a-poly-object shape is this rung.

## Landed (same turn)

Landed as phase n5f, exactly the shape above, with three corrections found while
implementing it.

1. **Member list, not a `case`.** `cr_poly_recv_call_is_spstr` uses
   `comp_poly_candidates(g, id)` — the *unfiltered* set — and the class id
   `pc[i].cls` (the chain walk already folds in the superclasses). It deliberately
   does NOT use `comp_poly_candidates_at()`'s `cls_fact_*` mask: that mask is the
   analyzer's runtime class fact and can exclude a class the *emitted* union still
   contains, and one class that answers a plain String would then reach the
   helper's `NoMethodError` arm where Ruby mutates. Every candidate must pass.
2. **Per-object ivar scope.** `cr_class_ivar_only_spstr`'s "no out-of-chain write"
   rule refused whenever ANY other class in the program wrote a same-named
   `@ivar`. Ruby ivars belong to the object, so that is a different slot; the rule
   now disqualifies only a write whose owner is a MODULE (transplanted by
   `include`), a DESCENDANT of the chain, or has no scope. Both real hazards stay
   refused: `class S; def reset; @label = "plain"; end` beside `class P`, and
   `class R < P; def initialize; @label = "plain"; end`.
3. **More than `[]=`.** Once the predicate exists the same call answers for the
   whole mutator family, so it also guards `<<`, `concat`, `prepend`, `insert` and
   the in-place case maps (`upcase!`/`swapcase!`/`downcase!`), whose union
   overloads already exist (`sp_mut_shovel`, `sp_mut_concat`, `sp_mut_prepend`,
   `sp_mut_insert`, `sp_mut_upcase`). A non-String arm raises Ruby's
   `NoMethodError` inside those helpers, so no placeholder is emitted.

Result: manifest delta exactly ONE program
(`test_string_index_assign_through_reader` refused -> emitted, hash
`393b925117…`), which builds and prints byte-identical output to CRuby and to the
committed `.expected`. The relaxed scope rule also governs the definite-ivar path
(`cr_ivar_slot_is_spstr_only`), and it changed no other program's emission.
A 10-program mutable-string subset (`string_ivar_reader_alias`,
`string_replace_prepend_insert_clear`, `string_boxed_local_container_element`,
`string_param_or_arm_handle`, `handle_shape_r11/r12`, `share_strings_prepend_override`,
`string_array_append_value`, `string_dedup_frozen_self`) is 10/10 PASS. Gate
green: agree=129 refuse=16 diverge=0, inventory 32 rows clean, 2,279 emitted.
No new ledger case: unlike n5d/n5e this rung is covered by a corpus program, so
the next full run is its regression guard.
