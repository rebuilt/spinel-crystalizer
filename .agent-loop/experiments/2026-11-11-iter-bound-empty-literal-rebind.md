# 2026-11-11 — a rebinding to `[]` keeps the declaration's carrier

Target: `test_iter_bound_evaluated_once` (BUILDFAIL).

## Measurement

At the loop HEAD the emitted program failed with

```
a = Array(SpValue).new
Error: type must be Array(Int64), not (Array(Int64) | Array(SpValue))
```

The program rebinds the same top-level accumulator once per statement
(`a = []` before each iterator). The FIRST binding is declared
`a : Array(Int64) = [] of Int64` because the local-write wedge asks
`cr_find_pushed_elem` (the pushes into `a` are all Integers).
Every later rebinding of the same local takes `cr_empty_literal_kind`,
which only looks at the analyzer's type of the empty literal (poly), answers
"boxed" and emits `Array(SpValue).new` — a different Crystal type for the same
slot. The subsequent pushes then box their element (the `poly_arrays` pin is
scope-keyed), which is self-consistent for the boxed writes but not with the
typed declaration.

So the decision is an EMITTER one, not an analyzer one: the analyzer already
types the literal poly; the declaration resolves it from the push evidence and
the rebinding does not.

## Change

`NK_LocalVariableWriteNode`: a rebinding (`nameset_has(locals, name)`) of a
bare empty array literal whose analyzer type is not concrete asks the SAME
`cr_find_pushed_elem`/`cr_pushed_spstr` question the declaration asks, and
emits `[] of T` when it resolves. A widened/unknown/refused scan keeps the
existing boxed fallback and its pin.

## Result

- Hand-measured: `crystal build --release` succeeds and stdout is
  byte-identical to CRuby (11 lines).
- Manifest delta exactly 2 programs: the target and
  `test_split_whitespace_with_nul` (a neutral re-emission that stays PASS).
- Targeted corpus run over both: 2 PASS.

The `undefined method '[]' for Int64` cluster the survey also names
(`test_local_read_before_widen`, `test_dup_untyped_index_write_shape`) is NOT
this seam: those locals keep the type Crystal's flow analysis gives them at the
read, and the read's semantics need a runtime kind dispatch (`Int64#[]`/bit
access, `.size`, `.to_s`, `.first`, `.itself` over the union), i.e. the parked
union-member/boxed-local model — parked in BLOCKERS.md this turn.
