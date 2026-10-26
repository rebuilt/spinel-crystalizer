# 2026-10-25 — `obj.x = v` answers v (assignment) vs the writer's value (send)

- Date: 2026-10-25 (iteration 38)
- Corpus key / file: `test_send_setter_returns_method_value` (DIFF, core-semantics)
- Hypothesis: the analyzer folds `obj.send(:x=, v)` and `obj.x = v` into one
  node, so the emitter cannot tell them apart (the P22u note's claim).
- Cheapest discriminating test: emit a probe containing both spellings and
  compare; then look for an analyzer marker.

## Evidence

Both spellings emitted `c.x=(5_i64)` — identical. But the analyzer DOES mark the
assignment-origin node: `call_is_setter_assign(nt, id)` is
`nt_attr_write(nt, id) && name_is_plain_setter(name)`. The C backend uses it to
seed a setter's result temp with the argument (`is_setter_val`). The Crystal
emitter never consulted it, so both forms answered the writer's return.

## Change

At the top of `cr_emit_call`, an assignment-origin plain-setter call whose RHS is
side-effect-free is wrapped as

```crystal
(<call>
 <rhs>)
```

which is Ruby's assignment value. A recursion guard keeps the wrapper from
re-wrapping the same node. A call-valued RHS keeps the writer's value (the
argument would otherwise be evaluated twice); that shape is a documented
limitation. A `send`/`public_send`/`__send__` form has no `attr_write` marker and
keeps the writer's value, as Ruby requires.

## Result

- Target: DIFF → **PASS** (all 7 lines).
- Manifest changed for 31 programs; all were re-run in one 31-file subset: the
  11 baselined PASSes stay PASS, the 16 BUILDFAILs stay BUILDFAIL, and the
  target is the only transition (DIFF→PASS).

## Follow-up

A setter assignment whose RHS is a call (`obj.x = f()`) still answers the
writer's value; making it exact needs the RHS bound once (the C backend's
temp-seeding). The corpus does not exercise that shape in a value position.
