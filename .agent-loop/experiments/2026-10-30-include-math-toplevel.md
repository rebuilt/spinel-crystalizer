# `include Math` at the top level (iteration 296)

## Hypothesis

`include Math` at the top level is refused as an unknown method, so the bare
`sqrt`/`hypot` calls and the `PI`/`E` constants it exposes never translate.
Crystal has no such mixin (`cr_include_decl` already skips `include Math` in a
class body), so the top-level form needs the same marker plus a mapping of the
bare names to Crystal's Math module.

## Probe

`Math.sqrt(16)` already emits and compiles; a bare `sqrt(16)` emits as
`sqrt(16_i64)` and fails (`undefined method 'sqrt' for top-level`), and a bare
`PI` emits as an undefined constant. Ruby's `include Math` makes the module
functions private instance methods of Object and its constants top-level
constants.

## Change

- A pre-scan records a top-level `include Math` (`g.includes_math`), and the
  statement itself emits nothing (Crystal's main has no class to mix into).
- A bare call to one of Math's module functions maps to `Math.<fn>(...)` (a user
  method of the name wins).
- A bare `PI`/`E` maps to `Math::PI`/`Math::E` (a user constant of the name
  wins).

## Result

The manifest delta is exactly one program:

```
REFUSED -> PASS  test_include_math_bare_names
```

No PASS lost; the ledger and the full gate are green. Expected at HEAD:
**PASS 1,196**, DIFF 56, BUILDFAIL 328, REFUSED 6,357.
