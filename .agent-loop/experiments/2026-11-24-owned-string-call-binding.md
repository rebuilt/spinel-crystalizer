# 2026-11-24 — a call's owned String bound to a mutated local (iteration 44, phase n76)

Item (from `## NEXT`): `test/share_call_past_plan_fresh.rb:89` —

```ruby
module Util
  def self.lit(x) = x.inspect
end
s = Util.lit(o)          # o is one of 73 classes; the call is typed UNKNOWN
names = { a: s, b: t }
s << "!"                 # <- refused: "method '<<' is not available on this receiver"
p names[:a], names[:b], s
```

`x.inspect` over a union of 73 classes defeats the analyzer (`Util.lit(o)` is not
`TY_STRING`), so the local is emitted as whatever the call answers — a Crystal
`String`, which has no `<<`. Ruby's answer is a fresh MUTABLE String, and the
program reads `names[:a]` after the append, so the buffer is shared by IDENTITY.

## Hypotheses

* **H1** — emit a static copy at the binding: `s = SpStr.new(Util.lit(o))`.
* **H2** — emit a single-evaluation temp plus a run-time test:
  `__spo0 = Util.lit(o)` then `s = __spo0.is_a?(SpStr) ? __spo0 : SpStr.new(__spo0)`
  (the prelude already carries `sp_spstr_hold` with this shape, line 1355).
* **H3** — add a `SpStr.wrap(v : String | SpStr)` overload to the unconditional
  prelude and route every such binding through it.
* **H4** — claim every method name whose tail is "a String the callee built" and
  refuse the rest by name.

## Measurements

1. **H1 vs H2 (hand-patched emitted `.cr`, `crystal build --release`, `diff -u`
   against CRuby's `.expected`).** For `_fresh` both are byte-identical. For
   `_reader` (where `lit` is `attr_reader` over a slot the constructor may fill
   with a caller-held String) H1 is WRONG and H2 is byte-identical: the handle
   must survive the binding when the callee already answers one. **H1 rejected.**
2. **H3**: `SpStr.wrap` sits in the unconditional prelude, so adding an overload
   re-emits all **2,346** emitted programs to buy one PASS. **Rejected.**
3. **H4** is what landed, narrowed: `cr_call_owned_str` / `cr_tail_owned_str`
   classify every spelling of the answer as *owned* (a builtin fresh build —
   `inspect`/`dump` only, NOT `to_s`, which answers self — an interpolation, a
   non-frozen literal, `String#*`, `dup`/`clone`, `raise` (answers no value), an
   owned inner call, a slot proven to hold only the handle, or `super` into one
   of those) or refuse. An `attr_reader`/Struct member whose slot may hold a
   plain String is NOT owned, so `_reader` and `_super_reader` keep the named
   refusal — honestly, not silently.
4. **Why the finished classifier did not fire** (an env-gated `fprintf` census,
   `CR_DBG_OWN`, tagging every `return 0` — three real bugs):
   * the receiver `Util` is a **module constant** and the analyzer types it
     `TY_ARGF`, not `ty_is_object`, so the "receiver is a program class" test
     never matched → new `cr_recv_is_program_class_const`;
   * `cr_program_defines_method` **skips singleton scopes**, which are exactly
     the `module Util; def self.lit` the call reaches → new
     `cr_program_defines_name_any`, plus a "the name must exist or be whitelisted"
     gate so a bare `main` method can't hijack the shape;
   * a bare `super` is `NK_ForwardingSuperNode`, not `NK_SuperNode` (node kind
     read out with `nt_type`), and the parent walk re-found the *same* scope and
     ran to the depth cap → both kinds are handled and the walk skips
     `own`/same `def_node`.
5. **The last gate was wrong, not the classifier.** `cr_local_mutated_string`
   passed but the read of `s` inside `names = { a: s, b: t }` is marked
   `strbuf_handle_demand` (analyze.c:28468-28517), and my refusal on that flag
   killed the rung. Relaxing it is sound: the copy *becomes* the local's value at
   the binding, and every write was just proved to be a String the callee built
   inside its own expression — nobody else can hold what the call returned, so
   the container store, the box, and a hand-off to a mutating method all see the
   one object. Measured: the six other programs whose emission changed
   (`reader_alias_takes_handle`, `reader_read_only_no_copy`,
   `self_new_pins_its_own_class`, `setbyte_handle_in_place`,
   `string_alias_from_reader_mutated`, `string_ivar_reader_alias`) all still PASS,
   including the two whose whole point is that a read-only reader does not copy.
6. **Dead end recorded**: `t = (Util.lit(+"T"), 1)[0]` looked like a further
   seam (a tuple read typed as its element union). A classifier arm for it was
   written and reverted — `NK_TupleNode` is not a node kind in this tree, and
   once gate 5 was fixed `_held_answer` needed nothing of the sort (`t` is never
   mutated, so only `s` takes the buffer, which is exactly right).

## Result

`share_call_past_plan_fresh` and `share_call_past_plan_held_answer` build with
`crystal build --release` and are **byte-identical to CRuby**. Manifest delta is
exactly 8 programs (2 REFUSED→emitted, 6 baselined PASSes re-emitted and
re-measured PASS). Gate green; difference ledger `agree=131 refuse=17 diverge=0`.

## Still refused (by name)

`share_call_past_plan_reader`, `share_call_past_plan_super_reader` — the answer
is a reader over a slot that may hold a caller-held String; keeping one object
through the binding needs the parked parameter-byref rung. `fresh_return_cycle_*`
(the tail reads a mutable-String ivar *conditionally*) is the same parked seam.
