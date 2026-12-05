# n270: an append on a `SpStr?` element read of a REST parameter

## Hypothesis

`test/string_arg_sequence_bang` emits `def m2(*__spr0)` whose body is
`t[0_i64].<<("!")`, while the call site passes `(k; a.upcase!)` -- a
parenthesised sequence whose value is the bang mutator's answer, which this
backend spells `sp_mut_upcase(a) : SpStr?`. `sp_rest` turns Crystal's splat
Tuple into `Array(SpStr?)`, so `t[0]` is `SpStr | Nil` and Crystal's `Array#
[]` element has no `<<`. Ruby appends through the handle and raises
NoMethodError for the nil. Emitting
`sp_str_shovel(sp_nil_recv(t[0]?, "<<"), "!")` makes the program byte-identical
(measured below).

## What was measured

Current emission (HEAD `4e6c22c76`):

```sh
bin/spinel --target crystal test/string_arg_sequence_bang.rb -S
```
```
def m2(*__spr0)
  t = sp_rest(__spr0)
  t[0_i64].<<("!")
end
...
m2((k
sp_mut_upcase(a)
))
p(a)
```
Corpus build error (`run/logs/test_string_arg_sequence_bang.build`):
`undefined method '<<' for Nil (compile-time type is (SpStr | Nil))`.

A temporary `fprintf` probe showed `srt = TY_POLY`, `comp_ntype(recv) =
TY_POLY`, the receiver is `NK_CallNode` `[]` over an `NK_LocalVariableReadNode`
whose `comp_scope_of` is the enclosing def's scope, and the splat argument is
`NK_ParenthesesNode -> NK_StatementsNode -> NK_CallNode(upcase!)` over a
`LocalVariableReadNode` (`a = +"a"`).

The trap: `cr_value_is_spstr` / `cr_read_is_spstr` answer from
`g->spstr_locals`, which the emitter fills in EMISSION ORDER, and the def body
is emitted before the top-level `a = +"a"` statement. So the first version of
the gate answered 0 at def-emission time. `cr_scan_spstr_params` already
builds the same fact as a PRE-PASS fixpoint (scope+name keys) and frees it;
that set is now kept on `CrGen.spstr_pre_locals` and consulted first.

## Hand-patched probe (before implementing)

`(sp_nil_recv(t[0_i64], "<<")) << "!"`, plus the `sp_nil_recv` helper and the
`NameError`/`NoMethodError` classes, builds and prints `"A!"` -- identical to
CRuby.

## Change

* `CrGen.spstr_pre_locals`: the `cr_scan_spstr_params` local fixpoint, kept for
  the emitter (duplicated keys; freed with the other name sets).
* `cr_arg_handle_or_nil`: peel parentheses/statements/binding, then accept a
  nil literal, a pre-pass mutable-String local (`cr_scan_is_spstr` over the
  pre-pass set), the emission-order SpStr facts, a bang mutator's answer
  (`cr_arg_bang_answer_spstr`: the same six zero-argument names
  `cr_spstr_bang_answer` claims, with the PRE-PASS receiver test), or a local
  bound to a bang answer.
* `cr_recv_is_rest_handle_elem`: `t[k]` where `t` is the ENCLOSING top-level
  def's REST parameter (no optionals/posts/keywords/kwrest, `comp_scope_of` is
  the def scope) and EVERY call site that resolves to that def
  (`cr_callee_scope`) puts a handle-or-nil value in the rest slot -- at least
  one. A splat/forwarding argument refuses.
* One arm beside `cr_local_binds_bang_answer`'s:
  `sp_str_shovel(sp_nil_recv(<t[k]?>, "<<"), arg)` with
  `uses_nil_recv`/`uses_no_method_error`, gated off a program-defined `<<`
  (`cr_user_method_ok`).

The nil-tolerant read (`cr_emit_recv_nilok`) keeps Ruby's out-of-range answer
(nil -> NoMethodError) instead of Crystal's IndexError.

## Result

* `test_string_arg_sequence_bang` BUILDFAIL -> PASS, byte-identical to CRuby
  (`"A!"`).
* Emission manifest delta: exactly one program (`test_string_arg_sequence_bang`).
  No other emitted `.cr` changes, so no other verdict can move.
* Counts at HEAD: 2,679 PASS / DIFF 38 / BUILDFAIL 133 / REFUSED 6,307.
