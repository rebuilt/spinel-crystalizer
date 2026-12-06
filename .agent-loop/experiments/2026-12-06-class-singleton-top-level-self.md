# 2026-12-06 — `class << self` at the top level (n291)

Item: STATE `## NEXT`, "class << obj (SingletonClassNode) — 11 sole-obstacle
programs". `cr_emit_sclass_obj` refuses every `class << X` with
`cr_unsupported("class << obj (singleton class)")`.

## Hypothesis

One node kind, one rung: emit each singleton class as a Crystal class and
dispatch calls on the receiver's identity.

## Disproved by a census

A temporary `SP_SCLASS_DBG` print of every `cr_emit_stmt` entry (name, class_id,
is_cmethod) plus `mc_find_def_self("self")` / `mc_class_by_name` /
`mc_class_singleton` lookups, run over all 11 programs (`/tmp/opencode/n291/dbg.*`).
Reverted; nothing but the two new functions remains in the tree.

| program | where the sclass node lives | body |
|---|---|---|
| `main_singleton_object_method` | top level | def, **rebinds** |
| `main_singleton_class_self_beside_object_method` | top level | two plain defs |
| `singleton_class_conditional_def` | top level | def **inside `if`** |
| `class_body_singleton_class_of_const` | `C` class body | def |
| `builtin_reopen_self_const` | `class Float` body | def — the node never reaches `cr_emit_stmt` (`cr_cls_core_reopen_name` guards `class Float`, and the program then stops on `Float === o`) |
| `share_strings_file_class_override` | top level, receiver `File` | plain defs — the peel is a `ConstantReadNode`, and `File` is the n643/n748 reopened-Crystal-stdlib collision |
| `class_body_local_scope` | **nowhere** (analyzer-hoisted) | assignments + def |
| `module_acc_dispatch_param_box` | **nowhere** | `attr_accessor` |
| `module_accessor_delete_chain` | **nowhere** | `attr_accessor` |
| `module_dispatch_param_widen` | **nowhere** | `attr_accessor` |
| `class_inherited_hook_defined_by_name` | **nowhere** | `def inherited` |

So the bucket is not one rung: 5 programs have the node in **no** scope body at
all (iteration 517's hoisting blocker), 2 sit in a class body, and 4 are emitted
as top-level statements — 3 on `self` and one on the constant `File`. A Crystal probe over the reachable shape is
what decides the design:

```
$ cat probe1.cr  # class Foo; end; class Object; def k; "obj"; end; end
$ crystal run probe1.cr
  p(Foo.new.k)   # => undefined method 'k' for Foo   (NOT "obj")
```

Crystal cannot add a method to every class at once, which rules out the general
`class << <obj>` model: the answer needs a run-time identity dispatch for every
call whose receiver might be the singleton's object. Ruby is the opposite —
`class << self` at the top level opens **Object**, so the method is visible on
every object. Both directions are unaffordable for the whole bucket, so only the
shape whose calls are all resolvable statically was claimed.

## What landed

1. `cr_emit_top_sclass` (called from the top-level statement arm before
   `cr_emit_sclass_obj`): the receiver must peel to a `SelfNode` **and**
   `mc_def_named(g->c, "self") < 0` — exactly the shapes the analyzer rewrote to
   a scope named `self` and `mc_number_top` numbered `<name>__main<n>`. The peel
   and the `self` scope agreeing was verified for all 11 programs: a class-body
   sclass def peels to `SelfNode` but resolves to its own class, and a hoisted
   def peels to a `ConstantReadNode`. Each body def is emitted with
   `cr_emit_method` into the `self` scope, i.e. as main's numbered method.
   Gated: body statements outside a def, a rescue operand or ensure body,
   `attr_accessor`/`attr_reader`/`attr_writer`, `defined?`, and a program with
   any `instance_eval`/`instance_exec` call.
2. `cr_sclass_body_rebinds`: `test_main_singleton_object_method` calls `h`
   bare inside `A.new.instance_eval { h }`. Ruby finds `A#h` (40); the emitter's
   bare-call rule finds main's `h__main4` (30) because Crystal has no receiver
   rebinding — a wrong answer, so it is refused by name.
3. Two call-site seams the new emission exposed. The main-singleton rule now
   only applies when the call is bare or on an explicit `self`
   (`SpRbObject.new().k()` must not pick `k__main1`), and a bare call on
   `Object.new` emits the main spelling when only a top-level def answers the
   name (`cr_recv_is_object_new`).

## Measurement

* target `test_main_singleton_class_self_beside_object_method`: REFUSED → **PASS**,
  byte-identical to live CRuby (`k`, `main`, `k`, `main`).
* the 11-program bucket subset (`crystal_corpus.sh` over `/tmp/opencode/n291/bucket.txt`):
  PASS 1, REFUSED 10 — the same answer CRuby gives for each refusal, and
  **0 regressions**.
* emission manifest delta: exactly one NEW-EMIT row. The unconditional-prelude
  `sp_obj_must_exist` is deliberately **not** used here (it would re-emit every
  program): the `is_a?(SpRbObject)` arm in the method-name resolver carries that
  shape instead, and the 615 programs that already emit the helper were re-run
  (477 PASS, unchanged).
* gate green: agree 178 / refuse 18 / diverge 0; inventory clean at 38 rows.

## Bucket size at this HEAD

Re-emitting all 9,159 programs with `SPINEL_CRYSTAL_WHYS=1`
(`/tmp/opencode/n291/why`, ~2.5 min at `-P 12`) gives **6,301** logs naming an
obstacle — the independent confirmation of the expected 2,700 PASS / 6,301
REFUSED — and **15** programs whose SOLE obstacle is `class << obj`: the 10 of
the surveyed 11 that stay refused, plus five the n289/n290 rungs exposed (their
first obstacle moved past a proc or `super` line): `module_singleton_accessor`,
`module_singleton_accessor_poly`, `singleton_class_block`,
`singleton_class_body_constants`, `singleton_class_visibility_def`. All five are
`class << self` **inside a class/module body** or `class << <Constant>` — the
class-singleton rung (the body's defs are `def self.m`), which is the next item.

## Conclusion

`class << self` at the top level with a plain-def body is a PASS. The rest of
the bucket is three separate rungs — the hoisted nodes (analyzer), a singleton
class of a **constant** (`class << File`, plus `B::T`), and any call whose
receiver may be another object (the parked class-value / dispatch-model rung).
A version of the identity-dispatch arm (`is_a?(SpRbObject) ? <main def> :
<recv>.<name>` — the `SpFrz.inspect` precedent) was measured over the 615
`Object.new` programs first and rejected for that reason: it changes a helper
block every one of them emits.
