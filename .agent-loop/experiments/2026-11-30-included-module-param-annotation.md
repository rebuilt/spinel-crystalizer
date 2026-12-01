# n154 — an included module's parameter annotation for a statically-nil argument

Item: residual (b) from n153.  Live instance:
`test/toplevel_include_copied_method_nil_arg.rb`.

## Measured facts

Emit at HEAD `ba1eb2717`:

```
module IM
def f(h : Int64)
  M.f(h)
end
end
module M
def self.f(h)
  sp_to_f_any((h || 0.0))
end
  include ::IM
end
include ::M
xs : Array(Int64) = [] of Int64
...
ys = Array(SpValue).new
puts("bare nil: #{f(nil)}")
```

`crystal build` fails:

```
In prog.cr:1885:21
 1885 | puts("bare nil: #{f(nil)}")
Error: expected argument #1 to 'f' to be Int64, not Nil
Overloads are:
 - IM#f(h : Int64)
```

So the parameter IS annotated (contradicting n153's note that it is
unannotated), and the argument is the emitter's own statically folded `nil`
(`ys[0]` on an empty array literal is Ruby's nil; the `[]` read folds —
`cr_static_array_len` + a literal out-of-range index).

Hand-patched `def f(h : Int64?)` builds and answers CRuby byte-identically
(`qualified: 5.0 / bare: 5.0 / bare nil: 0.0`).  So the fix is the annotation.

Analyzer types (temporary `CRDBG` print in `cr_emit_param_ann`):

| program | IM#f `h` | M.f `h` |
|---|---|---|
| target | ty=3 (TY_INT), nullint=0 | ty=50 (POLY/UNKNOWN), nullint=0 |
| `f(1)` + `f(nil)` probe | ty=3, nullint=0 | ty=3, nullint=1 |
| `f(nil)` only probe | ty=50 | ty=50 |

The analyzer resolves neither `f(nil)` nor the fold to IM#f, and
`cr_scan_nilable_params` cannot resolve a bare call to a method an INCLUDED
module defines: `cr_callee_scope` matches only `class_id == -1` or the
enclosing class, while `cr_user_method_ok_own` already accepts a bare call
through `cr_top_includes_reach`.

Also measured: `cr_fold_nil_at_definite_param` (the emitter's guard against
folding a nil into a definite parameter) cannot see the include-inherited
callee either (`cr_callee_class_scope` only handles a ConstantReadNode
receiver), so the fold happens and the annotation disagrees with it.

## Design

1. Populate `g->top_includes` before the pre-emission scans (the loop currently
   runs in Pass 1, after `cr_scan_nilable_params`), so the scan can resolve a
   bare call the way `cr_user_method_ok_own` already does.
2. `cr_scan_nilable_params` resolves a bare callee through
   `cr_top_includes_reach` when `cr_callee_scope` fails; and a call argument the
   emitter PROVES nil (the static out-of-range `[]` fold) is a trigger like a
   literal nil.
3. A statically-nil argument does not bypass the body gate blindly: accept the
   parameter when the body is exactly one call that forwards the parameter
   unchanged to another user method whose own parameter carries no definite
   annotation (so Crystal infers it per call site) or is nilable / nil-tested.
   The target's body is `M.f(h)` and `M.f`'s parameter is unannotated (ty=50).

Result on the target: `def f(h : Int64?)`, byte-identical to CRuby.
