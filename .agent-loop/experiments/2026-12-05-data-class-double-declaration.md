# 2026-12-05 — n285: a Struct/Data class declared twice (experiment)

Item (STATE `## NEXT`): a class body's CONSTANT is emitted twice when the type
was declared by `Name = Data.define(...)` and then reopened by `class Name`, so
Crystal stops at `already initialized constant Record::NAMES`
(`test/call_operand_conditional_in_order`, baselined BUILDFAIL).

## What the emitted file shows

`test/call_operand_conditional_in_order` emits `class Record` at line 1975 and
again at 2220 (`grep -n '^class Record'` on the emitted file), plus a second
`sp_box(v : Record)` / `sp_box_send(v : SpBox(Record))` pair. The two blocks
(`sed -n '1975,2077p'` and `sed -n '2220,2322p'`) are byte-identical —
`diff` says `IDENTICAL` — and `Pair` (a `Struct.new` with no reopen) is emitted
once. The minimal reproducer (n284's `/tmp/exp/nilkw/d_const.rb`, copied to
`/tmp/exp/n285/`) shows the same: blocks at 1948 and 2023 identical.

## Where each block comes from

Pass 1 of `codegen_program_crystal` walks the top-level statements and has TWO
arms that declare a type:

* `NK_ClassNode`/`NK_ModuleNode` (src/codegen_crystal.c:70677) →
  `cr_emit_class(&g, &c->classes[ci], ..., tstmts[k])` for `class Record`;
* `NK_ConstantWriteNode` (src/codegen_crystal.c:70747) →
  `cr_struct_def_ci` recognises `Record = Data.define(...)` and calls
  `cr_emit_class(..., node = -1)` for the SAME class index.

Ruby runs both statements (the factory creates the class, the class statement
reopens it), so both arms fire and the whole generated type — members, ctor,
readers, the reopen's constant and `self.` methods — is written twice. Crystal
re-defines the duplicate method bodies silently, so only a CONSTANT in the
reopen's body makes it a build error, which is why this family hid until a
program named one.

## Discriminating probes

1. **Hand-patch, drop the SECOND (`class Record`) block** from the emitted
   target (`sed '2220,2339d' target.cr`): builds, and its output is
   byte-identical to live CRuby 4.0.9
   (`diff -u ref.out got.out` clean). Same for the 6-line reproducer
   (`sed '2023,2097d' d_const.cr` → `BYTE-IDENTICAL`).
2. **Hand-patch, drop the FIRST (`Record = Data.define`) block** from the
   reproducer (`sed '1948,2022d' d_const.cr`): builds, answers `:some`, CRuby's
   answer. Either declaration alone is sufficient and correct — the blocks are
   identical, so the choice is which one OWNS the declaration.
3. **The nested twin is not broken.** `class Outer; Inner = Data.define(:a);
   class Inner; NAMES = ...; end; end` also emits `class Inner` twice, but there
   the two blocks are NOT identical (the constant is emitted once) and the
   program builds and answers CRuby's `:y`. So the fix is scoped to the
   top-level pair; the nested path is left alone.

## Decision

The class statement owns the declaration: it passes its own node to
`cr_emit_class`, so the emitted header carries the written superclass and the
refusals name the source line (`node = -1` skips both). The factory line's arm
therefore skips its emission when some top-level `class`/`module` statement
resolves to the same class index (`comp_class_index`, the same resolution the
class-statement arm uses), order-independent in either direction. Pass 2's
detached class-body statements are keyed on the class STATEMENT (`cb_def`), so
they are untouched.

## Landed

`cr_toplevel_class_stmt_for()` + the guard in the `NK_ConstantWriteNode` arm.
Manifest delta, targeted subset, gate result and PASS count: see the commit
message and `docs/internals/crystal-backend.md` (phase n285).
