# `Exception#message` on a POLY/union receiver (phase n257)

## Item

The BUILDFAIL survey over run `20261204-150030` named
`test_exc_message_identity_user_equal` at
`p(sp_ident(z, x.message()))`, where `x = n == 0 ? e : 3` is the union
`Exception | Int64`. The emitter already routes a definite `TY_EXCEPTION`
receiver through the class-name fallback and a begin/rescue VALUE through
`sp_exc_message_any`, but a POLY/UNKNOWN receiver kept the plain spelling, so
Crystal had to find `message` on every union member
(`Error: undefined method 'message' for Int64`).

## Hypothesis

A run-time dispatch over the union answers the Exception member and raises
Ruby's NoMethodError for any other member. The typed helper cannot be reused:
Crystal selects an UNRESTRICTED overload for a union argument, so
`sp_exc_message_any(union)` would take the generic raising arm even when the
runtime value is an Exception.

## Probe

A standalone Crystal program with the target's runtime shapes (the
`class Exception` message reopen, a `SpNamedError < Exception`, a user
`AppErr < Exception` with `def message; to_s; end`):

```crystal
def sp_exc_message_any_union(x)
  case x
  when Exception
    x.message
  else
    raise NoMethodError.new("undefined method 'message' for #{sp_nmethod_recv_name(x)}")
  end
end
```

For `x : Int64 | SpNamedError` it answers the exception's message; for
`Int64 | AppErr` it answers the user class's own; for a bare `7` it raises
`undefined method 'message' for an instance of Int64`. The return type is left
uninferred because a user exception class may override `message` with a
non-String (Ruby's `Exception#message` is a user method too).

## Change

- A zero-argument `message` read whose receiver kind is `TY_POLY`/`TY_UNKNOWN`
  and where no method of the name exists (`!cr_any_method_named`) emits
  `sp_exc_message_any_union(recv)` and sets `uses_exc_message_union` plus
  `uses_no_method_error`.
- The helper is appended through `cr_prelude_puts_recv_name` only when used, so
  programs that do not reach the shape are untouched.
- The begin/rescue VALUE arm (`sp_exc_message_any`), the definite
  `TY_EXCEPTION` arm and every definite receiver are unchanged.

## Measurement

`crystal_emission_manifest.sh generate` changed exactly 7 programs (the
programs whose emitted `.cr` gained the helper). A targeted
`crystal_corpus.sh` run over those 7 is 4 PASS / 3 BUILDFAIL against the same
4 PASS / 3 BUILDFAIL in the baseline: **0 PASS regressions, 0 new DIFF, 0
status changes**.

The assigned target moves from BUILDFAIL at `x.message` to BUILDFAIL at its
next seam: `a = AppErr.new(SpStr.wrap("app#{n}"))` — a user exception class
with no own `initialize` inherits Crystal's `Exception.new(String)` and does
not coerce a mutable-String argument (Ruby's `Exception.new(obj)` calls
`obj.to_s`, preserving a String's identity). Two further seams measured on the
same program after that one:

1. `z.equal?(e.to_s)` — the runtime `class Exception` reopen defines `message`
   but not `to_s`, so Crystal's generated no-arg `to_s` builds a FRESH String
   each call; Ruby's `e.to_s` answers the stored message object.
2. `v.equal?(e.message)` where `v = n == 0 ? W.new : 3` and `W#equal?` returns
   true — the union receivers use `sp_ident`, which ignores a program class's
   own `equal?`; dispatching it needs the emitted union's member list.

None of the other six changed programs reaches the new arm as its last
obstacle (`test_exception_bare_new_in_class_method` stops at
`Plain.new(:oops)` expecting String; `test_splat_gsub_runtime_length` at a
`Regex | String` `gsub` argument).

## Conclusion

The arm is correct and measured with no regression, but it buys no PASS this
turn: the target is a multi-seam program whose remaining blockers are the
user-exception constructor coercion, `Exception#to_s` identity, and the parked
union-member `equal?` dispatch. Counts at HEAD are unchanged at
**2,656 PASS / DIFF 38 / EXITDIFF 2 / BUILDFAIL 140 / REFUSED 6,323**.
