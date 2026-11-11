# `io.sync = v` answers v (iteration 903, 2026-11-11)

Assigned item: `test/io_sync_assign_value` (baseline BUILDFAIL). Probe tree:
`/tmp/exp/syncassign/`.

## Measured before the change

Emitter output for the program (`bin/spinel --target crystal … -S`):

```
p((io.sync = true
1_i64))                      # io.sync = 1   -- value OK (the setter wrapper)
p(io.sync?)
p((io.sync = false
nil))
p(io.sync?)
p(io.sync = true)            # io.public_send(:sync=, "yes") --- answers Bool!
p(io.sync?)
x = [io, 1_i64][ARGV.size()]
p((x.sync=(:on)              # <- build error
:on))
```

`crystal build` error:

```
Error: expected argument #1 to 'IO::FileDescriptor#sync=' to be Bool, not Symbol
Overloads are:
 - IO::Buffered#sync=(sync : Bool)
```

CRuby probe (`ruby probe.rb`, no ARGV):

```
1 / true / nil / false / "yes" / true / :on / false / false
[NoMethodError, "undefined method 'sync=' for an instance of Integer"]
```

and `p2.rb` for a non-IO receiver: `"undefined method 'sync=' for an instance of
String"`, for nil `"undefined method 'sync=' for nil"`. So Ruby's `IO#sync=`
**answers its argument** (rb_io_set_sync ends with `return sync`) on the IO arm
and raises `NoMethodError` on any other kind.

Three seams, all translated (not parked):

1. the VALUE answer for a desugared `public_send(:sync=, v)` (the analyzer
   lowers it to the `sync=` call, which is not `call_is_setter_assign`, so the
   generic setter-value wrapper never fired and Crystal's Bool answer leaked);
2. the value-position tap wrapper spelled `.<name>(__spset)` directly, which
   would have handed the raw argument to Crystal's `Bool` setter;
3. the union receiver `x = [io, 1][ARGV.size]` (`IO::FileDescriptor | Int64`):
   no single Crystal `sync=` exists, while Ruby dispatches at run time.

## Change

- `sp_io_sync_assign(io : IO, v : T) : T` sets `io.sync` from Ruby truthiness
  (`v != nil && v != false`) and returns `v`; the unrestricted overload raises
  Ruby's `NoMethodError` (`nil` spelled as Ruby spells it). Crystal's union
  dispatch picks the IO arm per member (probe: `p3.cr`).
- The `sync=` arm routes every IO-ish receiver through the helper and sets
  `uses_io_sync_any` / `uses_no_method_error`.
- New `cr_recv_may_io_mixed`: an index read of a MIXED array literal (one IO
  element and one other), or a local whose only write is such a read — the
  union-receiver gate.
- New `cr_io_sync_assign_call` makes both generic setter-value wrappers skip
  this call: the helper already answers the argument, and the tap form would
  have evaluated the receiver after the argument (Ruby evaluates it first).

## Result

- `test/io_sync_assign_value` BUILDFAIL→**PASS**, byte-identical to CRuby.
- Manifest delta is exactly two programs: the target and
  `test_io_pipe_sync_write` (the other `sync=` user); a 2-program corpus run
  reports 2 PASS (the other held).
- Gate green (`scripts/crystal_agent_gate.sh`), DIFF inventory unchanged
  (no new DIFF).

Counts at HEAD: PASS 1,822 / DIFF 31 / EXITDIFF 2 / BUILDFAIL 155 / REFUSED
7,150.
