# n166 — a nilable argument reaching a module_function's concrete parameter

Target: `test/module_function_extend_include.rb` (BUILDFAIL at HEAD, one of n165's
three exposures).

## Measured at HEAD

```
bin/spinel --target crystal test/module_function_extend_include.rb -S > prog.cr
crystal build --release -o prog.bin prog.cr
  prog.cr:1883:14 Error: expected argument #1 to 'Foo.coordinate' to be Int64, not Nil
  Overloads are:
   - Coordinates#coordinate(value : Int64)
```

The emitted shape:

```
module Coordinates
def self.coordinate(value : Int64)   # module_function class copy
def coordinate(value : Int64)        # module_function instance copy (include/extend)
end
class Foo
  extend Coordinates
  include ::Coordinates
def self.parse(arg : Int64?)   # widened because Foo.parse(nil) exists
  coordinate(arg)              # Crystal resolves to Coordinates#coordinate (extend)
end
def inst(arg : Int64)
  coordinate(arg)
end
end
```

Ruby answers the module's own `ArgumentError, "bad"` for the nil, so the call
site must NOT assert (``.not_nil!``): the callee's parameter has to take `Int64?`
and its body's `raise ArgumentError if value.nil?` must run.

## The two questions

(a) Does the pre-pass SEE `arg` as a maybe-nil argument? `cr_scan_nilable_params`
    detects a literal nil / a fold / `cr_call_may_nil` — a read of an already
    nilable LOCAL is none of those.
(b) Does it RESOLVE the bare call `coordinate(arg)` inside `Foo.self.parse` to
    the module's def scope? `cr_callee_scope(..., bare=1)` accepts only
    `class_id == -1 || class_id == cur_class(-1 at scan time)`, so no.

## Answer, measured

A temporary `SPINEL_CRYSTAL_DBG_SCOPES` print (removed before landing) showed
THREE scopes on the module def's node (def=6):

```
scope 1  class_id=0(Coordinates) cm=1 mf=1  def=6  (the module's own)
scope 7  class_id=1(Foo) inc=1 ext=0 origin=1 def=6
scope 9  class_id=1(Foo) cm=1 ext=1 origin=0 def=6
```

`cr_scope_for_def(def=6)` answers scope 1 — the scope the emitter spells twice
(`def self.coordinate`, then `def coordinate` with `is_cmethod` toggled off).
So the mark must land on the MODULE's scope, reached from a mixin COPY.

## Change

```c
/* new, before cr_scan_nilable_params */
static int cr_arg_read_may_nil(CrGen *g, int id, int depth);   /* local read
   whose LocalVar is nullable_int/obj_may_nil or a cr_param_is_nilable param */
static Scope *cr_callee_scope_mixin_copy(CrGen *g, const char *name, int call);
/* finds the is_include_copy/is_extend_copy/is_prepend_copy of the enclosing
   class's chain (cmethod body -> extend copy, instance body -> include/
   prepend copy) and answers cr_scope_for_def(copy->def_node) */

/* in the scan */
          cr_arg_read_may_nil(g, argv[a], 0) ||       /* any_nil */
    if (!callee && recv < 0) callee = cr_callee_scope_mixin_copy(g, nm, id);
      int nilread = ... cr_arg_read_may_nil(g, argv[a], 0);
      if (!lit_nil && !fold_nil && !fold && !maynil && !slice && !nilread)
        continue;
```

The widening itself is the existing rule (only a callee whose body
`cr_body_tests_local` answers takes `T?`), so the arm cannot ship a wrong
answer: it either widens a parameter a guard already handles or does nothing.

## Result

Emission delta is exactly ONE program. `test/module_function_extend_include`
BUILDFAIL→**PASS**, `diff` byte-identical to CRuby 4.0.9 and to the `.expected`.
117-program `module_function`/`extend` subset: PASS 26 / BUILDFAIL 2 / REFUSED
89, the only transition against the n165 tree being this one. Gate green
(`agree=161 refuse=17 diverge=0`).
