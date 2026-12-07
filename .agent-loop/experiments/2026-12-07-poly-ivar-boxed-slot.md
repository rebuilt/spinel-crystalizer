# 2026-12-07 — the poly/unknown instance-variable slot, measured as a whole

**Item.** `STATE.md ## NEXT` named the poly/unknown instance-variable slot: the
analyzer collapses an ivar whose assigned values disagree on kind to `TY_POLY`,
and the emitter refuses it — 122 programs at the start of the turn read
`instance variable '@x' is not in the Crystal subset` as their ONLY obstacle
(from the newest corpus run's `emission.log` files, `SPINEL_CRYSTAL_WHYS=1`).

**Hypothesis.** The emitter already has the model: `uses_boxed_ivars` /
`SP_IVAR_ANY` (`SpValue` slot + `sp_box`/`sp_unbox_as`/`sp_ivar_set`), used for
the pinned object-array slots. Force EVERY refused poly/unknown ivar into that
slot, re-emit, and see how far the corpus goes: if the bucket is one representation
gap, a large share of the 122 should build and answer.

**Experiment.** `src/codegen_crystal.c`'s ivar refusal site (~line 5080):
when `cr_mark_unsupported` is about to refuse an ivar whose receiver class chain
is a program class and whose static type is `TY_POLY`/`TY_UNKNOWN`, set the slot
to `SP_IVAR_ANY`, register `uses_boxed_ivars`/`uses_ivar_get`, and return
"mutable" instead of refusing. Rebuild, then re-emit the 56 programs whose WHYS
list has exactly one obstacle and that obstacle is an ivar:

```sh
awk -F'\t' '$2==1' /tmp/opencode/i26/nm/sole.tsv   # -> /tmp/opencode/i26/ivar56.txt
bash scripts/crystal_corpus.sh /tmp/opencode/i26/ivar56.txt /tmp/opencode/i26/runany2 8
```

Control (same list, `HEAD` tree): **56 REFUSED**.

**Result — treatment: 9 PASS, 12 DIFF, 35 BUILDFAIL.**

The 9 PASSes are real but the 12 DIFFs are fatal: a boxed slot answers through
Crystal's value semantics wherever Ruby's object identity and dispatch decide
the answer —

| program | diverging line |
|---|---|
| `attr_writer_alias_method_value` | `@h[:a] = v` through the attr WRITER: the boxed write re-reads instead of sharing |
| `class_eval_string_nested_singleton` | `@v` read answers the boxed `SpValue`, printed as a box |
| `equal_three_way_readers` | `equal?(@a, c.dup)` — box identity vs object identity |
| `hash_block_ivar_binding` | `case @a when 1` — Crystal's `===` on a box |
| `method_value_invisible_slot` | `@a` read in a `case` subject |
| `object_ivar_through_shared_reader` / `_method` | a shared reader over an ivar whose value is a String handle |
| `paren_object_array_ivar_setter` | `e.text = ...` — boxed setter value |
| `struct_member_nil_slot_undefined` | `@f` print argument |
| `to_proc_block_and_hash_default_ivar` | `@c` print argument |
| `untracked_ivar_read_through_send` | `@h[:a]` |
| `with_object_block_shadow_ivar` | `puts @a` |

The 35 BUILDFAILs are all *other* parked seams — `undefined method 'map'/'round'
/'zero'/'[]?' for SpValue`, `SpValue` to `SpStr.new`, `Array(Nil)#[]=` argument
kind, `setter 'text=' cannot have more than one parameter` — i.e. the parked
boxed-dispatch / emitted-union-member model, not the slot.

**Gate search (measured, negative).** `@x` alone carries no information:
`@last` and `@sync` each appear on BOTH the PASS side (`array_and_hash_last_plus`
`@last`, `attr_reader_setter_ivar_mutex_sync` `@sync` — both answer an Integer or
a Bool) and the DIFF side (`equal_three_way_readers` `@last`,
`paren_object_array_ivar_setter` `@sync` — both hold an object). A
name/kind/arity gate separates nothing; the three DIFFs that print the slot are
not gated by the value's kind either, because printing a box is wrong for any
value. So there is no cheap slice of this bucket.

**Conclusion — do not land.** The boxed slot answers 12 of 21 programs that get
far enough to answer *wrongly*, which is exactly the class of hidden divergence
the loop forbids. The bucket needs the same prerequisite the parked items
already name: dispatch and printing that read the boxed value's own class
(`sp_box_send`, and the print arms that unwrap an `SpValue`). Recorded in
BLOCKERS.md; the arm was reverted (`src/codegen_crystal.c` restored from HEAD,
rebuilt, tree clean).

**Follow-ups measured the same turn (both multi-piece, neither landed).**
- *alias / `alias_method`*: 6 sole-obstacle programs (3 `AliasMethodNode`,
  3 `alias_method`). A hand-written delegating `def new_name; old_name; end`
  inside the class body builds and prints CRuby's answer when the aliased reader
  is a concrete slot, so the emission shape is right — but three pieces stand
  between it and a PASS: (a) claiming the node is not enough, because the
  analyzer also registers the NEW name as a method and every call of it then
  refuses with `method 'two' is not in the Crystal subset` (line 62675's
  allowlist); (b) in `test_alias_to_reader_call` the aliased `attr_reader`'s own
  slot is boxed (`@wrapped_string : SpValue`, because `:ef` and `"gh"` are both
  assigned), so the delegating def answers a box — the same boxed-slot model
  this note's main item is blocked on; (c) the no-redefinition gate Ruby's alias
  capture needs (a name defined twice is `test_method_version_alias_reopen`,
  which must stay refused).
- *`Object#method`*: the 9 `method`-only programs split into 3 `pack` (the
  parked packing model), 3 `caller`/`caller_locations` (Ruby's caller array is not
  modelled at all: `caller_range`, `caller_locations`, `kernel_caller_wired`),
  and 3 `system` (`system_as_block_tail`, `system_splat_kernel_receiver`,
  `tail_system_p_value` — all three only print Ruby's true/false, so
  `Kernel#system` is a self-contained helper and is the next item). `lazy` (3
  more: `array_lazy_each_block`, `lazy_to_a_beside_user_to_a`,
  `safe_nav_tap_then_nil`, plus `range_blockless_enumerators`) needs a
  hand-written lazy enumerable: this Crystal stdlib ships no `enumerable/lazy`
  (`crystal run` of a `require "enumerable/lazy"` probe fails with "can't find
  file 'enumerable/lazy'"), so the name cannot be translated, only implemented.
