# The `StandardError`-constant family (iteration 32, phase n218)

The refreshed sole-obstacle histogram named 14 programs whose only obstacle was
the constant `StandardError` outside a rescue clause. Rebuilding the set from
`SPINEL_CRYSTAL_WHYS=1` over the 242 programs that mention `StandardError`
found **10 sole-obstacle programs**, split by position:

| position | programs |
| --- | --- |
| class-value (`.new`) | `bang_exception_object`, `exception_inspect`, `exception_new_nil_message`, `exception_nonstring_to_s`, `exception_set_backtrace`, `exc_message_identity_user_equal` |
| ancestry (`is_a?(StandardError)`) | `exception_subclass_custom_method`, `exception_user_subclass`, `isa_namespaced_exception_collision`, `rescue_walks_class_hierarchy` |

`class X < StandardError` was already emitted with the `Exception` base
(`cr_exception_superclass`), so subclassing itself was never the obstacle.

## Class-value subset — measured first

`StandardError` names no Crystal type, so `StandardError.new(msg)` was refused at
the constant read. Crystal's `SpNamedError` already carries the RUBY class name,
so the constructor is expressible:

```
StandardError.new(msg)  ->  SpNamedError.new("StandardError", msg.to_s)
StandardError.new(nil)  ->  SpNamedError.new("StandardError", "StandardError")
```

Ruby reads nil (and a missing argument) as "no message", which renders the class
name. The arm is placed after `cr_exc_new_alias_arg` so the existing SpStr
identity rewrite keeps its programs. `SpNamedError` gained an `inspect(io)`
override (`#<StandardError: x>`); without it Crystal printed
`#<SpNamedError: x>`.

Measured over the 10 sole-obstacle programs: **5 REFUSED→PASS**, and
`exc_message_identity_user_equal` moved REFUSED→BUILDFAIL (it needs the message
object's identity through `e.message`, i.e. the mutable-String handle model).

## Ancestry subset — measured second

`x.is_a?(StandardError)` cannot be a Crystal type test: `StandardError` is
spelled `Exception`, which also covers the Ruby classes OUTSIDE StandardError
(`SystemExit`, `ScriptError`, ...). Three pieces, each measured:

1. A receiver whose static class is a program class (`TY_OBJECT_BASE + i`) folds
   from its Ruby parent chain (`cr_class_non_std_exc`, already in the tree).
2. An `TY_EXCEPTION` receiver (a bare `rescue => e`) goes through the existing
   `sp_std_error?` predicate the modifier rescue uses.
3. `class X < RuntimeError` must actually inherit Crystal's `RuntimeError`:
   `cr_exception_superclass` used to fall back to `Exception` for every builtin
   parent except `StopIteration`, which made `b.is_a?(RuntimeError)` answer
   false where Ruby answers true (the first measurement of (1)+(2) alone turned
   `isa_namespaced_exception_collision` REFUSED→DIFF on exactly that line, plus
   its `ancestors` tail reading `Object` where Ruby reads `StandardError`).
   `cr_exception_superclass` now attaches `cr_exception_name(parent)` whenever
   that is a REAL Crystal class, and `cr_exc_builtin_chain` (probed against
   CRuby 4.0.9) supplies the ancestry above a builtin exception parent for
   `Klass.ancestors` and `Klass.superclass`.

## Result

474 programs re-run (the 206 whose emission changed, plus every `.ancestors` and
`StandardError` program): **11 REFUSED→PASS**, **1 REFUSED→BUILDFAIL**
(`exc_message_identity_user_equal`), **0 PASS regressions, 0 new DIFF**.

Gains: `bang_exception_object`, `exception_inspect`, `exception_new_nil_message`,
`exception_nonstring_to_s`, `exception_set_backtrace`,
`exception_subclass_custom_method`, `exception_user_subclass`,
`isa_namespaced_exception_collision`, `rescue_walks_class_hierarchy`,
plus `call_plan_object_result` and `exc_is_a_constant_path`, which the wider
`is_a?`/superclass spellings also cleared.

No inventory row is owed: the one DIFF in the set
(`test_case_when_matcher_any_subject`) is a baselined `method-version` row.

## Not claimed

`StandardError` as a bare VALUE (`p StandardError`, a class-value argument), and
`StandardError.new` with a message whose identity must be observable, keep their
current refusal/build seam. `Errno::*` chains and the DidYouMean/ErrorHighlight
modules Ruby's core exceptions include stay out of `cr_exc_builtin_chain`.
