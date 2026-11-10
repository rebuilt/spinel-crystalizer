# `exit(<union status>)`

Date 2026-11-10 (iteration 876). Frontier: STATE iteration 875's item 3
(`exit_poly_status`, a 5-line program).

## Hypothesis

`exit(h["status"])` on a `{ "status" => 0, "note" => "text" }` hash reads a
status the compiler knows only as `Int64 | String`, while Crystal's `exit` takes
`Int32 | Process::Status`:

    Error: expected argument #1 to 'exit' to be (Int32 | Process::Status),
    not (Int64 | String)

## Probes

1. CRuby's `exit` rule: an Integer exits with it (`status & 0xff`), `true` with
   0, `false` with 1, and anything else (String, Float, nil, Symbol) raises
   `TypeError: no implicit conversion of <Kind> into Integer`. `test/exit_poly_status`
   exits with status 0 after printing "before exit".
2. Crystal has no `TypeError` class; the emitter appends
   `class TypeError < Exception` when `uses_class_render_type_error` is set, so
   the helper turns that flag on.

## Change

A kernel-call arm for `exit(<arg>)` whose argument the analyzer leaves POLY or
UNKNOWN (the true/false LITERAL arm keeps its direct spelling) emits
`exit(sp_exit_status(<arg>))`. The gated prelude helper classifies the value:
`Int32`/`Int64` arms, a `Bool` arm, and a generic arm that raises Ruby's
TypeError with Ruby's class names ("nil" for nil, "Float" for a float, "Integer"
for any integer width).

## Result

`test_exit_poly_status` BUILDFAIL→**PASS** (stdout "before exit", exit status 0,
byte-identical to CRuby). Manifest delta is exactly that program; no PASS
program in the corpus calls `exit(`. Expected next adoption: PASS 1,793,
BUILDFAIL 177, REFUSED 7,155.
