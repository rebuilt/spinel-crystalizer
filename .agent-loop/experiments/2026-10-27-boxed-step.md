# 2026-10-27 — blockless `step` on a poly/union receiver

- Date: 2026-10-27 (driver iteration 32 / loop 73)
- Item: `test_boxed_range_step` (`wrong number of arguments for 'Int64#step'`).
- Hypothesis: Ruby's `step` means different things per receiver arm — a Range
  takes the STEP, an Integer/Float takes a LIMIT (and an optional step) — and
  Crystal's `Int#step` takes no argument at all. A runtime dispatch helper per
  arity can answer it.

## Change

- New codegen fact `cr_value_emitted_union`: an element read of a MIXED array
  literal (`[(1..10), 5][0]` — the element kinds differ) and a local bound from
  one emit a Crystal UNION although the analyzer gives one TyKind. Tracked in
  `union_locals` (scope-stacked, populated at the first binding).
- A blockless `step` (1 or 2 args) whose receiver is poly/unknown **or**
  union-emitted goes through `sp_step1`/`sp_step2`:

  ```crystal
  def sp_step1(x : Range, a)   # Range#step(step)
  def sp_step1(x : Int, a)     # Integer#step(limit)      -> (x..a).step(1)
  def sp_step1(x : Float, a)
  def sp_step1(x, a)           # NoMethodError, Ruby's text
  def sp_step2(x : Int, limit, by)     # (x..limit).step(by)
  def sp_step2(x : Float, limit, by)
  def sp_step2(x, limit, by)
  ```

  A zero step raises Ruby's `ArgumentError: step can't be 0` (Crystal says
  "Zero step size"); a negative Range step keeps Crystal's empty answer (Ruby's
  `(1..10).step(-1).to_a` is `[]`). `class NoMethodError < Exception` is emitted
  with the helpers because Crystal has no such class.

The branch first landed inside `cr_emit_index_call` (wrong function) and never
fired; moved to the top of `cr_emit_call_special`.

## Result

```
test_boxed_range_step  BUILDFAIL -> PASS
```

Manifest changed for 2 programs: this one, and `test_boxed_endless_float_step`
(still BUILDFAIL: it also uses the BLOCK form of step and `Enumerator#next`, which
these Array-answering helpers do not cover). Expected corpus: **PASS 911, DIFF 72,
BUILDFAIL 351, REFUSED 6,603**.
