# 2026-10-27 — a wrong-arity user call raises at run time

- Date: 2026-10-27 (driver iteration 30 / loop 71)
- Item: `test_missing_positional_arg_warns` (`wrong number of arguments for
  'M.run!' (given 3, expected 4)`).
- Hypothesis: CRuby raises `ArgumentError` at RUN time for a statically visible
  omitted required argument; Crystal rejects the call at compile time. Emitting
  the raise preserves Ruby's behavior, including for calls in code that never
  runs (`def never_called; M.run!(1); end`).

## Change

In the generic user-call path (`cr_emit_call`), after resolving the callee:

- resolve the callee with `cr_callee_scope_of_node` (which also resolves a class
  method like `M.run!`; the instance-only `cr_callee_scope` did not);
- when the call has no keywords, the callee is a real body, it has only plain
  required parameters (`nparams == nrequired`, no rest/post-rest), and `argc <
  nrequired`, emit

  ```crystal
  raise ArgumentError.new("wrong number of arguments (given 3, expected 4)")
  ```

  instead of the short call.

Ruby's message is `wrong number of arguments (given 3, expected 4)`, so a
program that rescues and prints it matches. A call with keywords/splat keeps its
own path, and an optional-parameter method (`expected 2..3`) is not claimed.

## Result

```
test_missing_positional_arg_warns  BUILDFAIL -> PASS
```

The manifest changed for exactly that program (1,336 emitted / 6,603 refused
unchanged). Expected corpus: **PASS 910, DIFF 72, BUILDFAIL 352, REFUSED 6,603**.
