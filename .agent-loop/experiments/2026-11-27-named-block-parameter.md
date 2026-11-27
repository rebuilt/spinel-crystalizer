# 2026-11-27 — phase n139: the named block parameter, `def m(&blk)`

## Item

Iteration 113's frontier item (state-archive 106): Ruby's named block parameter
`def m(&blk) … blk.call(x) … end`. The sole-obstacle bucket that emits a
`def …(&name)` was 33 programs; iteration 107 had measured the
block-passing rung at +1 PASS / +32 exposures and parked it.

## Hypothesis and design questions

1. A `def` whose body uses the named block answers nothing Ruby without a
   Crystal *named* block parameter, so the signature must be `&blk : ...`.
   What does Crystal accept there?
2. Where do the block's parameter types come from? The analyzer records no
   block type for the parameter — `a_block_parameter_parameter_has_no_type`.
3. Is `s->yields` the right claim? (It is what 107 relied on.)

## Probe 1 — Crystal's spellings for a named block parameter

| spelling | result |
|---|---|
| `def m(&blk : (Int64) -> _)` | compiles |
| `def m(&blk : (Int64) -> Nil)` where the body returns a String | **rejects** the call site (`block flag restricts return type to Nil`) |
| `def m(&blk : (Int64, Int64) -> _ = nil)` | **rejects** — "block parameter with restriction cannot have default value" |
| `def m(&blk)` (unrestricted) | compiles but `blk.call(5)` answers `Nil` |
| `def m(&blk : -> _)` (zero parameters) | compiles, but `blk.call(5)` is a **compile error** |

Conclusion: emit `&blk : (T1, T2) -> _` — `_` for the return because the
several `blk.call` sites of one def can answer different types — and do **not**
emit Crystal's optional form (`| Ti | Nil = nil`), which Crystal rejects once a
restriction is present. A method that genuinely takes an optional block is a
named refusal.

## Probe 2 — where the types come from

`SP_NodeDebug` on `test/block_param_call_value_return.rb` shows the analyzer
leaves `block.call(…)` **untranslated**: the body keeps a `CallNode` whose
receiver is a `BlockParamNode` and whose name is `call`. So the def's own body
gives the arity and, through `cr_map_type` on each argument node, the parameter
types. Two `blk.call` sites with a different arity, or a String argument (the
mutable-String model would emit an `SpStr` the restriction does not hold), keep
the refusal.

## Probe 3 — `s->yields` is NOT "the body yields" (disproves 107's gate)

A `CR_BP_DEBUG` print over the bucket showed defs with `s->yields == 1` whose
body has no `YieldNode` at all (e.g. `def inner(&block); @log << block.call("x"); end`
inside `class Cap`, and `def call; block.call; end`): the analyzer sets
`yields` because *some call site* hands that name a block. Claiming Crystal's
anonymous `&` for those bodies broke 17 programs with
`undefined local variable or method 'block'` — the body's `block.call` is not
rewritten to `yield`. The gate therefore reads **the body**, not `s->yields`.

## Rung (as landed)

`cr_blkparam_rung()` claims the named parameter only when every test holds, and
refuses by name otherwise:

- the body has no `yield`, no `block_given?`/`iterator?`/`__block_given__p`
  (Crystal's anonymous `&` answers none of those), no `&blk` used as a value,
  not a `proc {}` form, not the analyzer's lowered `yield`;
- every call site of that def passes exactly the same arity and no splat or
  `&expr` (a splat or forwarded block means Ruby's *optional* block);
- each argument's type maps through `cr_map_type`, at most one site answers an
  `SpStr`, and the whole walk stays inside `CR_SCAN_DEPTH`;
- no nested `def` in the body (the emitter does not nest signatures).

The signature emits `&name : (T1, …) -> _`; `g->cur_blkparam` records the name
and the `blk.call(...)` arm of `cr_emit_call_special` (ahead of the polymorphic
dispatch, which would route a `TY_PROC` receiver to the boxed `SpValue#call`)
emits `name(...)`.

## Gate

- bucket (33 sole-obstacle programs): 5 PASS, 28 REFUSED, **0 BUILDFAIL, 0 DIFF**
  (the 6th newly emitted program, `user_define_method_class_name`, is not in the
  stale census's sole-obstacle list for this name — it cites another obstacle and
  now passes anyway, which is why the blast radius is 6 and not 5)
- whole `def …(&x)` family (538 programs mentioning one): PASS 10, REFUSED 527,
  BUILDFAIL 1 — that BUILDFAIL (`test_ordered_string_recv_byte_face_writeback`)
  is in the adopted baseline already, so 0 regressions.
- manifest delta: **exactly 6 programs** (2,448 emitted, was 2,442), and all six
  go REFUSED→**PASS** byte-identical against CRuby —
  `block_forward_self_call`, `block_param_call_value_return`, `proc_arg_object`,
  `proc_form_uncalled_source`, `user_define_method_class_name`,
  `user_define_method_instance_name`. So the whole-corpus blast radius is +6
  PASS, 0 other move.
- `crystal_agent_gate.sh`: **green** — build, refusal gate, `emission manifest` ok,
  `crystal-diff-inventory: PASS (34 DIFF programs classified)`,
  `crystal-difference-test: PASS (agree=141 refuse=16 diverge=0)`.

## Measured, not landed (next rung)

26 of the 28 still-refused programs cite `fwd` as an extra obstacle: `g(&blk)`
forwards the block. Crystal spells that `foo(a, &blk)` **inside** the
parentheses; the emitter's block handling only ever appends `do … end` after
the call, so no current path produces the forward. `g(&blk, 1)` is also
rejected by Crystal's parser, so the argument order would need Ruby's rule.
That, not this rung, is the large remaining bucket.
