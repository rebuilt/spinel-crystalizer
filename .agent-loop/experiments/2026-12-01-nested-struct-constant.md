# n177 — a `Struct.new`/`Data.define` factory assigned to a constant inside a module/class body

## Hypothesis

The analyzer already registers a `Name = Struct.new(...)` constant at any
lexical depth (`stamp_const_write_encl` sets `sg_encl_class`, `register_structs`
copies it into `ClassInfo.enclosing_class`), so the emitted-name machinery
(`cr_emit_parent` / `cr_emitted_class_name`) already spells a nested class
`R::Cam`. Only the Crystal emitter lacks the arm: a class-body
`NK_ConstantWriteNode` goes through `cr_emit_stmt(..., 1)` (the "pure
declaration" path), which emits `Cam = Struct.new(...)` verbatim and therefore
hits `cr_missing_method`'s `Struct#new` row.

## Measurement at HEAD (edac945b3)

All six handoff programs still refuse ONLY on that row (`unsupported=1`):

```
test/const_get_literal_resolves.rb              :6   module R; Cam = Struct.new(:t, :z)
test/each_with_index_sum_block.rb               :19  st = Struct.new(:x, :y)          (a LOCAL)
test/nested_class_named_like_untabled_builtin.rb:25  module A; Monitor = Struct.new(:x)
test/nested_struct_name_collision.rb            :24  class Arena; TreeNode = Struct.new(...)
test/struct_new_splat_constant.rb               :7   class Regexp; Token = Struct.new(*TOKEN_KEYS) do ... end
test/tail_iter_call_receiver.rb                 :32  module M; Only = Struct.new(:v)
```

Five are a CONSTANT inside a module/class body. The sixth
(`each_with_index_sum_block`) binds the factory to a LOCAL — that needs the
class-value model (a Crystal local cannot hold a type), so it stays refused.

A nested plain class already emits correctly (`module R; class Cam ... end` ->
`class Cam` inside `module R`, uses spelled `R::Cam`), so the spelling machinery
the rung needs is in place.

The splat member list is already resolved (`resolve_symbol_list` follows a
constant written once to a symbol array literal), so
`Token = Struct.new(*TOKEN_KEYS)` registers its three members.

## Plan

In `cr_emit_class`'s body walk, a `NK_ConstantWriteNode` that `cr_struct_def_ci`
recognises, whose registered class's `enclosing_class` is THIS class, is emitted
as the generated Crystal type at its own position (recursively through
`cr_emit_class`, exactly like a nested `class X` node) instead of the verbatim
write.

## Result

`cr_struct_def_nested_ci(g, node, self_ci)` (a two-line helper over
`cr_struct_def_ci` + `enclosing_class`) gates one new arm in `cr_emit_class`'s
body walk; the generated type is emitted at the write's own position with its
leaf name, so every use site keeps the `R::Cam` spelling the existing
`comp_class_index` + `cr_emitted_class_name` machinery already produces.

Manifest delta is exactly **7 programs** (2,572 emitted / 6,587 refused of
9,159) — bigger than the six, and correctly so: two more programs carried a
nested Struct constant and refused on it as one of several obstacles
(`test_block_param_widen_multi_struct`, `test_compact_class_alias_head_scope`).
All seven were re-run through the corpus harness:

* **5 REFUSED→PASS**, byte-identical to CRuby 4.0.9:
  `test_block_param_widen_multi_struct`, `test_compact_class_alias_head_scope`,
  `test_nested_struct_name_collision`, `test_struct_new_splat_constant`
  (the splatted `*TOKEN_KEYS` member list plus its `do ... end` body inside a
  reopened `class Regexp`), `test_tail_iter_call_receiver`.
* 2 REFUSED→BUILDFAIL exposures at their own next seam, both measured:
  * `test_const_get_literal_resolves` — `k = Object.const_get("R::Cam")` then
    `p k.new(1.5)`. The class value in a LOCAL is emitted correctly (`k =
    R::Cam`), but Ruby's Struct constructor accepts FEWER members than the
    class has (the omitted ones are nil) and `cr_struct_short_ctor` only finds
    a short site whose receiver is a `ConstantReadNode`; and even with the
    site found, `j.new(4.5).t + 1` reads a member as an arithmetic OPERAND,
    which `cr_member_reads_accept_nil` refuses because Ruby answers nil there.
    Two rungs, neither this one.
  * `test_nested_class_named_like_untabled_builtin` — three different leaf
    classes named `Monitor` (`Outer::Monitor`, `G::T::MonitorTrace::Monitor`,
    `A::Monitor`), and the program calls the STDLIB `Monitor#synchronize` on a
    top-level `Monitor.new` the backend has no model for. Multi-rung.
* `test_each_with_index_sum_block` stays REFUSED: its factory is bound to a
  LOCAL (`st = Struct.new(:x, :y)`), and a Crystal local cannot hold a type —
  the parked class-value model, deliberately out of this rung's scope.
