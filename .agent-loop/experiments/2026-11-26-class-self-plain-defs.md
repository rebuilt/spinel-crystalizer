# n137 candidate — `class << self` whose body is plain defs (frontier bucket `class << obj`)

Date: 2026-11-26 (iteration 111)
HEAD at start: 9dcb4b495 (n136; HEAD expects PASS 2,314 / DIFF 34 / EXITDIFF 2 / BUILDFAIL 86 / REFUSED 6,722)

## Census (fresh, post-n136)

`SPINEL_CRYSTAL_WHYS=1` per program over the 171 programs whose source mentions
`class <<` (`/tmp/n111-whys.tsv`), and a full-corpus re-census in
`/tmp/n111-census.tsv`.

* 171 programs mention `class <<`; **19 refuse on `` `class << obj` `` as their
  ONLY obstacle** (the handoff's 18 plus one more).
* The refusal comes from `cr_emit_expr_raw`'s `default:` arm via
  `cr_kind_why(NK_SingletonClassNode)` (src/codegen_crystal.c:19501): the
  class-body walk in `cr_emit_class` has no branch for `NK_SingletonClassNode`,
  so the node falls into the "side-effecting statement in a class/module body"
  detach, Pass 2 emits it as a statement, and `cr_emit_stmt`'s default routes it
  to `cr_emit_expr`.

## The 19, grouped by shape

| shape | programs |
|---|---|
| `class << self` in a class/module body, body = plain `def`s only | `class_singleton_def` |
| `class << self` with `private/protected/public def` | `singleton_class_visibility_def` |
| `class << self` with constants + defs | `singleton_class_body_constants` |
| `class << self` with defs inside `if`/`unless` | `singleton_class_conditional_def` |
| `class << self` in a reopened builtin | `builtin_reopen_self_const` |
| `class << self; attr_accessor` on a MODULE (module-singleton accessor dispatch) | `module_singleton_accessor`, `module_singleton_attr_accessor`, `module_singleton_self_accessor`, `module_accessor_delete_chain`, `module_accessor_nil_check`, `module_acc_dispatch_param_box`, `module_dispatch_param_widen`, `respond_to_module_singleton_accessor` |
| `class << Const` / `class << obj` (an object or a named constant, not self) | `singleton_class_object`, `singleton_class_block`, `class_body_singleton_class_of_const`, `class_inherited_hook_defined_by_name` |
| a LOCAL write + `p` inside `class << self` (a body statement in the singleton body) | `class_body_local_scope` |

## Discriminating experiment

Question: does the analyzer register `class << self; def m; end; end`'s def as a
**cmethod of the enclosing class**, so the emitter only has to place it?

```sh
cat > /tmp/exp/n111/a.rb <<'EOF'
class C
  class << self
    def cls_method; "singleton"; end
  end
  def self.alpha; "a"; end
end
EOF
bin/spinel /tmp/exp/n111/a.rb -S | grep cls_method
```

Result: the C backend emits `sp_C_s_cls_method` beside `sp_C_s_alpha` — the same
`<Class>_s_<method>` class-method spelling. **The analyzer already attaches the
def to the class as a singleton (cmethod) scope; only the Crystal emitter drops
the node.** So the rung is an EMISSION gap, not a value-model gap.

Second probe: `def self.cls_method` alone builds and runs (`true` / `false` from
`C.respond_to?`), i.e. the cmethod emission path itself is sound.

## Plan (smallest change)

`cr_emit_class`'s body walk gains a branch: a `NK_SingletonClassNode` whose
receiver is `self` and whose body is nothing but plain `def m` statements (no
receiver on the def, a scope the analyzer marked `is_cmethod` on THIS class)
emits each def with `cr_emit_method`, exactly like the `NK_DefNode` branch.
Everything else keeps today's named refusal: `class << obj` on an object or a
constant, `attr_accessor` in the singleton body, a visibility wrapper, a
conditional def, a constant, a body statement.

Gate (must all hold, else the node falls through to today's refusal):
1. receiver, through parentheses, is `NK_SelfNode`;
2. the body is a `StatementsNode` with >= 1 statement and every statement is
   `NK_DefNode` with no receiver;
3. every such def has a scope with `is_cmethod` set and `class_id` == this
   class (the analyzer must agree the method belongs here).

## Landed (gate, 4th condition)

The three gates above plus a fourth: the enclosing class's own name is not one
the emitter reopens under a DIFFERENT Crystal spelling
(`cr_cls_core_reopen_name`).

Measurement that produced it: the first build (three gates only) moved exactly
three manifest rows -- `class_singleton_def` and `nested_module_singleton_name`
REFUSED→PASS (byte-identical) and `builtin_reopen_self_const` REFUSED→BUILDFAIL:

```
In /tmp/n111-d.cr:1882:9
 1882 | p(Float.big?(1.0), Float.tiny(), Integer.limit())
                  ^--- Error: undefined method 'big?' for Float.class
```

Probed in Crystal directly (`/tmp/exp/c1/f2.cr`, `f3.cr`, `f4.cr`): a
`def self.big?` written inside `struct Float64 ... end` is NOT reachable as
`Float.big?` -- Crystal keeps the alias's own metaclass -- and writing
`struct Float ... end` instead reopens a SEPARATE type that loses
`Float::INFINITY` (`undefined constant Float::INFINITY`) and `Float.new`
(`undefined method 'new' for Float.class`). So a class method defined by
`class << self` inside a reopened builtin needs the call site spelled through the
class VALUE, which is the parked class-value rung; until then such a body keeps
the named refusal. With the fourth gate `builtin_reopen_self_const` is REFUSED
again, and the manifest delta is exactly the two PASS programs.

## Measurement hazard hit this iteration

Two `make` jobs for `bin/spinel` were running at once (a foreground build whose
output was truncated by the tool timeout, then a second one). The binary the
first left behind emitted 1,869 lines for a probe whose current build emits
1,701, including a `class Float` reopen header that the committed code spells
`struct Float64` -- i.e. a STALE OBJECT. Every measurement in this note was
re-taken after `touch src/codegen_crystal.c && make -j12 bin/spinel`, one job at
a time. Consequence for the next turn: never launch a second build before the
first has finished, and re-run the manifest diff after any doubt.
