# 2026-10-27 — boxed array element stores (`<<`/`push` on an uncertain receiver)

Item: `test_rescue_value_empty_container` (the iteration-159 REFUSED→BUILDFAIL
follow-up) and the `Array(SpValue)` push family from the BUILDFAIL survey.

## Hypothesis

A receiver whose analyzer type is a poly array (or a union that contains one)
may be emitted as `Array(SpValue)`, and then `a << x` / `a.push(x)` stores the
raw argument: Crystal rejects it (`expected argument #1 to 'Array(SpValue)#push'
to be SpValue, not Int64`). The static type cannot say which concrete array
Crystal inferred, so the emitter's existing `cr_recv_pin_kind` (locals/ivars/
constants the pin scan registered) fires for only part of the family.

## Experiment (pure Crystal, before the emitter)

`/tmp/opencode/ov.cr` probed Crystal's overload resolution on the shape the
emitter would emit:

```crystal
def sp_store(a : Array(SpValue), x) : Nil ; a << sp_box(x) ; end
def sp_store(a : Array(T), x : T) : Nil forall T ; a << x ; end
```

- a narrowed `Array(SpValue)` picks the boxing arm (`[1, 2, "s"]`);
- a narrowed `Array(Int64)` picks the generic arm (`[7]`);
- a union `Array(SpValue) | Int64` dispatches at run time per member.

So the element type does not have to be guessed statically at all.

## Emitter + measurement

- `sp_store_any(a, x)` (append) emitted only when used, called for `<<`/`push`
  when the receiver is `TY_POLY_ARRAY`, a poly receiver with a non-string
  argument, or a value the emitter knows is a union.
- `String#<<` shares the name, so a container-element read with a string-ish
  argument (`rows[i] << "!"` on an `Array(SpStr)`) keeps the existing string
  path; without that guard seven baselined PASSes regressed
  (`String#<<`, `hash/chained index`, `inner_container_alias_string_mutated`,
  `issue_3227`, …). `unshift` is excluded from the dispatcher (the helper
  appends; the pin path keeps its own `.unshift`).

Measured on the 32-program manifest-diff subset:

```
2 PASS gained   0 PASS regressions   0 status changes elsewhere
  BUILDFAIL -> PASS  test_issue_2919            (a `[]`-default parameter)
  REFUSED   -> PASS  test_rescue_value_empty_container
```

Two DIFF programs' text moved and stayed DIFF (inventory rows still valid).
`test_ivar_array_pushed_through_boxed_param` stays BUILDFAIL one seam later (a
`Array(Int64)` parameter receiving the boxed ivar).

## Measured but NOT landed: `Array#insert`

An `insert` arm on the same helper fixed the store, but
`test_string_array_insert_element` then builds and dies at the *next* seam:
`a[0] << "!"` on a boxed `SpStr`. The boxed dispatch (`SpValue#sp_send` →
`sp_scalar_send`) has a `<<` arm only for a plain `String`; `SpStr` falls into
the scalar path and raises `undefined method '<<' for SpStr`. Fixing it means
editing `sp_scalar_send` in `crystal_runtime.h` (an always-emitted helper, so
every emitted hash moves) — a separate rung. The arm was reverted, so
`string_array_insert_element` and `polyarray_insert_delete_at` keep their named
BUILDFAIL.

## Conclusion

Landed: +2 PASS (expected adopted-relative PASS 987, BUILDFAIL 305, REFUSED
6,570). The boxed-array-store BLOCKERS row is closed. Next rung from this
measurement: give `sp_scalar_send`'s `<<` arm an `SpStr` branch (boxed string
append), then re-land the `insert` arm.
