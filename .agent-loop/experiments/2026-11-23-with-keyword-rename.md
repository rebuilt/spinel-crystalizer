# 2026-11-23 — `with` is a Crystal keyword: what exactly is uncallable?

Iteration 26 measured the target (`experiments/2026-11-23-adoption-20261123-135349.md`
§4): `test/ctor_block_return_spliced_caller.rb` dies with a *syntax* error, and
hand-renaming the emitted `def with` plus its bare call site to `sp_rb_with`
makes the program build and print **byte-identical to CRuby**. This note fixes
the shape of the rename before writing it.

## 1. Probe: every spelling of a `with` call (four minimal Crystal programs)

```crystal
def with(x); x + 1; end
p with(1)                     # Error: expecting identifier 'yield', not 'NEWLINE'
```
A bare `with(...)` is a parse error at the top level.

```crystal
class C
  def with(x); x + 1; end
  def m; with(1); end         # Error: expecting identifier 'yield', not 'NEWLINE'
  def n; self.with(2); end    # parses
end
p C.new.with(3)               # parses (the receiver form is fine)
```
**A bare `with` is a parse error in EVERY scope — including a class body that
defines its own `with`** (this was not in iteration 26's note). The `self.`
qualification parses inside a class body; a receiver-qualified call always
parses.

```crystal
def with(x); x + 1; end
p self.with(3)                # Error: there's no self in this scope
```
`self.` is therefore NOT available where Ruby reaches the private Object method
bare — the top level (and a top-level `def`) — which is exactly the shape the
target program is in.

```crystal
def sp_rb_with(x); x + 1; end
class D
  def m; sp_rb_with(5); end   # 6
end
p D.new.m
p sp_rb_with(6)               # 7
```
A renamed TOP-LEVEL def is callable bare everywhere, including from a class
body. So the rename is a complete replacement for the uncallable spelling.

## 2. Consequence for the design

- Rename the **def** only for a **top-level** scope (`Scope.class_id < 0`, the
  same test `MACROS8` uses at `src/codegen_crystal.c:47972`): that is the def
  Ruby reaches from a bare call with no `self`, and it is emitted as a plain
  Crystal top-level `def`, so one spelling change moves every declaration.
  A method of the name on a program class keeps its name — `recv.with` already
  parses, and renaming it would push the change into every name table
  (`sp_box_send`, `sp_respond_any`, `define_method`) for no measured gain.
- Rename the **bare call site** when the call resolves to that top-level def:
  the enclosing class chain does not answer the name (Ruby would reach the class's
  own method, whose def keeps the name) and the instance_eval rebinding does not
  either (cr_emit_call qualifies that one with a receiver temp, which parses).
- `select` is NOT folded into this rung: it already has its own arm
  (`src/codegen_crystal.c:45641`, `self.` + a top-level def refusal, iteration
  663), and it is a channel keyword *macro*, not the `with … yield … end`
  keyword. Only `with` is measured, so only `with` is in the list.

## 3. Corpus reach

`grep` over `test/*.rb` finds 15 programs with a `with` def or bare call. Their
baseline status: `ctor_block_return_spliced_caller` **BUILDFAIL**, all 14 others
**REFUSED** at other seams (`block_forward_value_class`,
`instance_eval_trampoline`, `issue_3226`, `empty_array_literal_splat_push`,
`dup_in_base_method_subclass`, …). So the expected move is **+1 PASS**, and any
REFUSED→BUILDFAIL among the others is an exposure to record, not chase.
