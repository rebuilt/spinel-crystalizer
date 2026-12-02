# 2026-12-02 — `class << self` bucket: sized after the lambda-argument slice was parked

The handoff's fallback item was "the 11-program `class << self` with conditional
defs bucket (def inside if/unless inside class << self), which needs the
method-VERSION model, not a gate". Measured here so the next item is chosen from
facts.

## Census

```
xargs -a <corpus list> grep -lE 'class[[:space:]]*<<'   -> 171 programs
SPINEL_CRYSTAL_WHYS=1 over those, sole-obstacle == "`class << obj`"  -> 18
```

The 18 split by the shape that actually blocks them:

| shape | programs | what it needs |
|---|---|---|
| `module M; class << self; attr_accessor :x; end; end` | 9 (`module_acc_dispatch_param_box`, `module_accessor_delete_chain`, `module_accessor_nil_check`, `module_dispatch_param_widen`, `module_singleton_accessor_poly`, `module_singleton_self_accessor`, `module_singleton_attr_accessor`, `module_singleton_accessor`, `respond_to_module_singleton_accessor`) | a module-class-level storage slot (see the probe below) |
| conditional def (`if`/`unless` around a def) | 2 (`singleton_class_conditional_def`, and the guarded `private def` in `singleton_class_visibility_def`) | the method-VERSION model (`def` inside a condition defines some methods and not others; the C backend emits one `_condN` body per branch plus a load-point dispatcher — `bin/spinel test/singleton_class_conditional_def.rb -S` shows `sp_L_s_h5___cond1/2` and a runtime chain) |
| `private`/`protected`/`public def` inside `class << self` | 1 (`singleton_class_visibility_def`, also conditional) | visibility emission for singleton defs (Crystal `private def self.m` exists) |
| body STATEMENTS (`a = :sym; p a`, `puts`, constant assignments) | 3 (`class_body_local_scope`, `class_body_singleton_class_of_const`, `singleton_class_body_constants`) | class-body statement emission (a separate named refusal) + constant placement |
| `class << self` inside a BUILTIN reopen | 2 (`builtin_reopen_self_const`, `share_strings_file_class_override`) | the gate excludes every core reopen; for a class-form core type (File, String, IO, …) the def would be fine, but the Float/Integer struct aliases (`Float.tiny` does not resolve to `Float64.tiny`) need the call-site type mapping. `share_strings_file_class_override` is the mutable-String model on top. |
| `class << Const` (a program class/module) with plain defs or with ivar state | 2 (`class_body_singleton_class_of_const`, `singleton_class_block`) | the analyzer attaches a `class << Const` body's defs to Const as class methods (verified via the C backend: `sp_G_s_hi`); the emitter's `cr_emit_sclass_obj` only accepts defs attached to a `__sg_N` synthetic class, so a gate for the constant-receiver form plus its class-level-ivar state (`Registry`) is needed |
| `inherited` hook via `class << Base` | 1 (`class_inherited_hook_defined_by_name`) | the class-creation hook model |

## Probes for the module-accessor shape

* Crystal modules accept `@@slot : (String | Int64 | Nil) = nil` plus
  `def self.slot` / `def self.slot=(v)` and answer the union read correctly
  (`/tmp/exp/lambda-arg/mod.cr`, prints `sqlite`, `30`, `false`, `true`).
* `p Foo.respond_to?(:x)` on a program module whose `def self.x` exists already
  answers CRuby's `true/false` at HEAD (`/tmp/exp/lambda-arg/rt.rb`).
* A Ruby source-level `@@x` is REFUSED by the backend (`ClassVariableReadNode`,
  3 total), so the storage must be an emitter-side model (a per-module boxed
  slot, or the existing poly-global machinery) rather than a source rewrite.
* `class << File; def executable?(…)` would be fine in Crystal as
  `class File; def self.executable?`, so the `cr_cls_core_reopen_name` gate is
  broader than it needs to be for class-form core types; the only program that
  would gain (`share_strings_file_class_override`) also needs the mutable-String
  model, so it does not change the count.

## Conclusion

The conditional-def bucket is 2 programs and needs the method-VERSION model (the
C backend's own `_condN` + load-point dispatcher), so it stays parked with that
unblock. The largest coherent sub-rung in this area is the 9-program
module-singleton-accessor family, which needs a per-module class-level slot
(boxed), not a version model. That is the next item.

No source change landed. HEAD stays at PASS 2,461 / DIFF 34 / BUILDFAIL 115 /
REFUSED 6,547 (n190).
