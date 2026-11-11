# The frozen model for a user object (iteration 35, 2026-11-11)

## Hypothesis

Ruby's per-object frozen bit is observable through three surfaces only: `freeze`
(answers the receiver), `frozen?` (reads the bit) and a mutation (raises
`FrozenError`). A small runtime registry keyed by object identity plus an
emitted `FrozenError` class (Crystal has none) is enough for the four corpus
programs the survey named, provided the checks land at the mutation sites (not
at method entry) and a program-defined `freeze`/`frozen?` still wins.

## Programs (all REFUSED before this iteration, survey `20261111-060621`)

- `test/bareword_freeze.rb` — bare `freeze` in `initialize`, `def seal = freeze`
  chained through `.items`.
- `test/freeze_user_object.rb` — `frozen?`, attr writer and ivar writes after
  freeze, CRuby's `FrozenError` message with `inspect`.
- `test/poly_ivar_set_frozen.rb` — boxed/Struct receivers, value evaluated
  before the frozen check.
- `test/ivar_set_array_widen.rb` — `freeze if @a.size > 4` (never fires).

## Probes (`/tmp/exp/freeze`)

- Crystal's default `inspect` of a class with ivars is exactly Ruby's
  `#<Sealed:0x... @x=1, @tag="s">` (only the address differs, which the tests
  normalise).
- `object_id` exists on `Reference` only; a `case o; when Reference then
  o.object_id; else o.hash.to_u64; end` key compiles for a generic parameter and
  for a `K | S | 0` union. A registry array typed `Array(Object)` is rejected by
  Crystal ("can't use Object as the type of class variable"), hence the id set.
- Top-level code may call a module defined later in the same file (Crystal
  hoists type definitions), so the module is emitted where the pre-scan learns
  `has_freeze_call`, before the class pass.

## Implementation

- `CrGen.uses_frozen_model` / `uses_frozen_error`; `cr_scan_freeze_facts` also
  records a `FrozenError` constant mention and forces the class when anything
  freezes.
- Prelude (gated): `class FrozenError < Exception` (unless a user class wins)
  plus `module SpFrz` with `key`, `freeze` (generic, returns its argument so
  `Box.new.seal.items` keeps the concrete type), `frozen?` and `check` raising
  `can't modify frozen <Ruby class name>: <inspect>`.
- `cr_emit_call`: `freeze`/`frozen?` on a definite user object or a poly/unknown
  receiver (not nilable, not boxed) emit `SpFrz.freeze(recv)` /
  `SpFrz.frozen?(recv)`; a bare call is `self`. The earlier static `frozen?`
  arm (immediates, and the static false answer when no freeze exists) is
  untouched, and a program-defined method keeps `user_meth`.
- Mutation checks, all gated on `has_freeze_call` and an instance method of a
  reference class (not `initialize`): the plain ivar write and its
  value-position twin emit `(SpFrz.check(self); @x = v)`, the compound
  arithmetic write the same, the synthesized attr writer emits a
  `SpFrz.check(self)` line, and `sp_ivar_set` checks at entry (the caller has
  already evaluated the value, which is Ruby's order).
- `cr_exception_name` maps `FrozenError` to the emitted class.
- `e.message`/`e.to_s` on an exception is emitted with the class-name fallback
  (a non-nil String), so the union-`sub`/`gsub`/`slice` refusal no longer claims
  it (the `msg` fact already existed for the union detector; the fallback is
  only used when no program method of the name exists).

## Measured failures on the way (each fixed)

1. Wrapping the `initialize` assignment in a sequence broke Crystal's
   "doesn't explicitly initialize @x" check, so `initialize` skips the check.
2. An endless-def body (`def poke = (@x = 2)`) goes through `cr_emit_expr`'s
   value-position ivar arm, not the statement arm: it needed the same wrapper.
3. `freeze_user_object`'s `e.message.sub(...)` was refused as a union receiver;
   the message fallback makes it a String.
4. `ivar_set_array_widen` then built and CRASHED on `@a.insert(@a.size + 2, 9)`:
   `sp_store_insert_any`'s boxed overload called Crystal's `insert`, which
   raises past the end. It now applies Ruby's rule (pad with nil, negative
   index from the end + 1) — the boxed carrier can hold nil.
5. `P#run`'s `c = @a.repeated_permutation(1) { |q| q }` answers the receiver in
   Ruby and nil in Crystal; the value-position special arm now binds the
   receiver and answers it (a block that can break keeps the plain form).

## Result

Over the 856-program freeze/insert/permutation-named subset
(`scripts/crystal_corpus.sh`, against the driver's run `20261111-060621`):

- **8 REFUSED→PASS**: `bareword_freeze`, `freeze_user_object`,
  `frozen_instance_variable_set`, `issue_3078`, `ivar_set_array_widen`,
  `object_freeze_flag`, `object_identity_predicates`, `user_value_object_freeze`.
- 1 REFUSED→**DIFF**: `dir_entries_children` — its `e.message.sub` now emits and
  the disagreement is CRuby's `No such file or directory @ dir_initialize - …`
  against Crystal's `Error opening directory: …` text (pre-existing
  message-text divergence, its inventory row is OWED at adoption).
- 4 REFUSED→BUILDFAIL exposures at the NEXT seam each program was hiding:
  `gc_ivar_set_receiver_root` (a block `count` arity), 
  `iter_elem_handed_to_appender` and `string_concat_value_snapshot` (the SpStr
  block-parameter marking), `sort_block_nil_answer` (a comparator block). Two
  more were converted back to honest refusals: a computed-name
  `instance_variable_set/get` now refuses by name instead of emitting a native
  Crystal call (Crystal's ivars are static), and the `sp_ivar_set`/`sp_ivar_get`
  receiver is parenthesized, because a multi-line `case` receiver broke the
  argument list in `gc_ivar_set_receiver_root`.

`poly_ivar_set_frozen` stays REFUSED: the analyzer adds `@z` (from
`instance_variable_set`) to the Struct's ivar list, so the constructor-call
check (`argc != nivars`) refuses it and a Struct cannot carry a dynamic ivar at
all; that is the parked Struct value model, not this rung.

Struct receivers are part of the model: a frozen Struct's member writer and its
synthesized `[]=`/`[]=` overloads check the registry (content-keyed through
`hash` for a value type, since Crystal `Value` has no `object_id`). That closed
`issue_3078`, whose `a.x = 5` / `b[0] = 5` on frozen Structs must raise
`FrozenError`.
