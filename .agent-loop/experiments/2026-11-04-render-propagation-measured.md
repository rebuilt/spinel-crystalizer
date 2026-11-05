# Render propagation into `map`/`each` blocks, and three more measured dead ends

Date: 2026-11-04 (iteration 669) — no source change: the one implemented
candidate was measured, gave no gain and one exposure, and was reverted.

## 1. Render propagation into a block (implemented, measured, REVERTED)

The non-render `.class` refusal family (53 programs) includes the very common
`p a.map { |x| x.class }`: the emitted `.class` is refused because the class-name
shim is a DISPLAY value and the block body sees `class_render = 0` (only the
direct arguments of `p`/`puts`/`print` carry the flag).

Candidate: capture `g->cur_ctx.class_render` at the top of `cr_emit_call` (the
children clobber `cur_ctx`) and re-set it around `cr_emit_block` for
`map`/`collect`/`each`/`select`/`reject`/`filter`/`flat_map`/`each_with_index`
when the call itself sits in a rendered position.

Measured: the probe `p [1.0].map { |x| x.class }` then prints `[Float]` like
CRuby, and the manifest delta is 4 programs. Running all four:

```
test_boxed_tms_times: REFUSED -> BUILDFAIL
test_box_random_argf, test_concat_value_unheld_receiver,
test_each_with_object_seed_widens: unchanged
```

No gain: `test_boxed_tms_times` (the family's only member whose first obstacle
was `.class`) then fails at its NEXT seam (Process::Tms `utime`). Reverted; the
tree is at HEAD.

## 2. `define_method` with a compile-time name

`class C; define_method(:answer) { 42 }; end` is a plain `CallNode` with a
`SymbolNode` and a `BlockNode`, and the analyzer reports `methods=0` — it
creates NO scope for the defined method, so the emitter cannot emit a `def`
alone: the call sites (`obj.answer`) would still refuse through the
receiver-typed allowlist. A compile-time `define_method` therefore needs an
analyzer-side synthesized scope (or an emitter-side per-class name table plus a
receiver gate), not an emission arm. Deferred.

## 3. `nil << x` on a nilable receiver

`h = { k: (s || nil) }; h[:k] << "!"` emits `(SpStr | Nil)#<<` — a build error,
where Ruby raises NoMethodError on the nil arm. The receiver is a HASH ELEMENT,
which the emitter's nilable-receiver assert (`cr_recv_nilable_ivar` /
`_reader` / `_getter` / `nilable_locals`) does not cover; adding hash-element
nilability is the parked nil-extension model, not an assert site.

## 4. A deliberately undefined method on a union receiver

`d.no_such_method` (`Dir | Int64`) emits a raw call and build-fails; Ruby raises
NoMethodError. Emitting a raise for "a name that is neither a builtin nor a
program method" is unsound here because the emitter's allowlist is deliberately
incomplete (many Crystal stdlib names are absent), so the rule would turn
working raw emissions into raises. Not taken.

## State

Tree at HEAD (`13ab85fe3`), gate green (manifest PASS, inventory PASS at 32
rows, ledger agree=107 refuse=19 diverge=2). Counts unchanged:
**PASS 1,579 expected / DIFF 32 / BUILDFAIL 278 / REFUSED 7,268**.
