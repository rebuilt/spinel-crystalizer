# 2026-11-13 — a maybe-nil user-method answer at a `def self.` parameter

Item: `test/issue_3212.rb` (BUILDFAIL). The handoff's hypothesis was that
`cr_call_may_nil` "does not read the `if`/ternary whose arms are a String and
nil, which is exactly the body above".

## Probe (iteration-34 HEAD, `bin/spinel --target crystal -S`)

Four programs, the same `def maybe_string(flag) flag ? " " : nil end` tail,
varying only the CALLEE:

| file | callee | emitted |
|---|---|---|
| p1 | top-level `def crash(value)` | `crash((maybe_string(true)).not_nil!)` — assert FIRES |
| p2 | `module Crash; def self.call(value)` | `Crash.call(maybe_string(true))` — no assert |
| p3 | `class Box; def self.call(value)` | `Sp_Box.call(maybe_string(false))` — no assert |
| p4 | top-level, tail `[1]`/`nil` (unannotated param) | no assert (param not definite) |

## Result — hypothesis DISPROVED

`cr_call_may_nil` DOES read the ternary tail: `an_tail_answers_nil` walks the
`IfNode`, counts the nil arm in `tc.nils`, and p1 emits the assertion. The
`String`-vs-`Array` answer does not matter (p4's parameter is simply not
definite).

The real blocker is the CALLEE, not the tail: `cr_arg_needs_nn` is reached only
through `cr_emit_arg1`'s `callee`, and the call emitter sets it behind
`user_meth = cr_user_method_ok(...)`, whose qualified-call arm requires
`ty_is_object(rt)` (`cr_user_method_ok_own`). A class/module VALUE receiver is
not `ty_is_object`, so `callee` is NULL for `Crash.call(...)`/`Box.call(...)`
and the whole argument rule is skipped.

## The unblock

`cr_callee_scope_of_node` (4780) already resolves exactly this shape — for a
`NK_ConstantReadNode` receiver it walks the class by name for its `is_cmethod`
scope of the same name — and the emitter already trusts it for the
wrong-number-of-arguments raise (`acal`, 33977). Reuse that resolution for the
nil assert, narrowed to the `is_cmethod` walk so no builtin receiver can be
resolved to a same-leaf user method there. `cr_arg_needs_nn` therefore gains the
call node; nothing else about the rule changes, so iteration 885's other half
(a callee that nil-TESTS the parameter is widened to `T?`, never asserted)
still applies, as do the `cr_param_is_nilable` / `pl->nullable_int` /
`cr_body_tests_local` guards.
