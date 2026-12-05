# n283 — a class method's name must not swallow the instance reader (2026-12-05)

Target: `test/cmethod_self_call_nullable_boxed` (baselined BUILDFAIL). First
Crystal error at HEAD `4e0b40bb8`:

```
Error: expected argument #1 to 'raise' to be Exception or String, not Bool
  ... p(raise ArgumentError.new("wrong number of arguments (given 0, expected 1)").nil?())
```

## Hypotheses and the discriminating programs

1. **Name resolution (the real cause).** `Setup = Data.define(:reu)` beside
   `class Setup; def self.reu(size_kb)` made `read.reu` (an INSTANCE read of the
   member) resolve to the CLASS method: `cr_callee_scope()` answered an
   `is_cmethod` scope for a NON-bare receiver, and that scope's one parameter is
   what emitted the arity guard as the *value* — `raise ...` answering Bool to
   `.nil?`. Ruby never reaches `def self.` through `obj.name`. The class-value
   route (`A.defaults`) is a separate function, `cr_callee_scope_of_node`, which
   keeps its own lookup, so declining the cmethod here costs nothing. Confirmed:
   `!bare && ... && !sc->is_cmethod` and the reader is found instead.

2. **Precedence (true, not needed).** The same arity guard emitted in VALUE
   position is `raise ArgumentError.new(...)`, and Crystal's call-with-parens
   binds tighter than `raise`, so a postfix chain attaches to the *argument*:
   `raise X.nil?()` — exactly the error above. With (1) landed the guard is no
   longer emitted for this program, so the hazard is latent here; the guard is
   NOT parenthesized by this step. Landing `(raise ...)` would re-emit the
   baselined PASS `test_missing_positional_arg_warns`, so it needs its own
   measurement. Recorded as a residual.

3. **The member read answers a BOXED value.** After (1) the program BUILDS but
   `p read.reu.nil?` prints `false` where CRuby prints `true`, and the ternary
   takes the truthy arm. The emitted reader is `def reu; @reu; end` over
   `@reu : SpValue`, so its answer is an `SpValue`: Crystal's `.nil?` and its
   truthiness on the box are not Ruby's. The emitter's boxed seam already answers
   `.nil?` as `.sp_nil?` and a condition as `.truthy?`, but it never saw this
   reader: `cr_getter_answers_boxed_ivar` requires `cr_ivar_assigned_in_init`, an
   AST walk for a user-written `initialize`, and a Struct/Data member is assigned
   by the SYNTHESIZED constructor, which has no AST. Measured with a temporary
   print: the member's reader IS in `cl->readers`, so the miss was the
   assignment test, not the reader list.

   Rejected variant: registering the reader through `cr_scan_returns_boxed`
   (a "tail is an ivar read whose slot spells SpValue" arm). It cannot fire —
   a Data member's reader is SYNTHESIZED, so no scope with a `def_node` exists
   for it, and the pre-pass walks scopes with `def_node >= 0`. Reverted.

   Rejected variant: making `cr_ivar_assigned_in_init` answer 1 for a Struct/Data
   member. That function also feeds the NILABLE-declaration decision (phase n913),
   so widening it moves declarations across the corpus. The `synth` flag is local
   to the boxed-value predicate instead.

## Landed

* `cr_callee_scope`: a call WITH a receiver resolves to the scope of the
  receiver's class, never to an `is_cmethod` scope of it.
* `cr_getter_answers_boxed_ivar`: for a Struct/Data class, a name that is one of
  its members counts as assigned (`synth`), so a poly member's reader answers the
  boxed slot and the boxed `.nil?`/truthiness seam fires.

## Measurement

Emission manifest delta is exactly 3 programs — the target plus
`test_boxed_hash_local_walk_params` and `test_call_operand_conditional_in_order`
(both reached by the callee-resolution change). All three re-run through the
corpus harness:

```
PASS       test_cmethod_self_call_nullable_boxed     (was BUILDFAIL, byte-identical
                                                     to live CRuby 4.0.9)
BUILDFAIL  test_boxed_hash_local_walk_params         (held; next seam is a
            `Hash(SpValue, SpValue) | SpValue` union calling `transform_keys`)
BUILDFAIL  test_call_operand_conditional_in_order    (held; doubly emitted class)
```

0 PASS regressions, 0 new DIFF. The minimal probe
`/tmp/opencode/exp/p2/a.rb` (`Data.define(:a)` + `def self.mk`) answers CRuby's
four lines before and after, because there the member's slot is `Int64?`, not
`SpValue` — the boxed path is only for a poly member.

## Corrected record

An earlier draft of this note claimed a 4-program delta including
`test_missing_positional_arg_warns` (the parenthesized guard) and a 32-program
"members cluster" subset. That subset list was INVALID — most of its file names
do not exist (`test/member_*.rb` is not a corpus family) — so no Data-nilability
conclusion from it stands. The three names above were each checked against
`test/crystal_corpus_baseline.txt`.

## Measured next seam (for the following turn)

`test_call_operand_past_eighth_in_order` (baselined BUILDFAIL) has exactly ONE
Crystal error: `expected argument 'reu' to 'Setup.new' to be Int64, not
(Int64 | Nil)` — the same `Setup`/`def self.reu` shape, this time a keyword
constructor argument. `cr_member_arg_may_nil` recognises the receiverless `new`
inside the class's own class method, and the keyword arm asks
`cr_value_may_nil_arg`, whose CallNode arm resolves the bare call
`reu(input.int())` through `cr_callee_scope(..., bare=1)`. That bare branch
accepts a scope only on `g->cur_class` or the top level; whether it now sees
`Setup.reu` after (1) has to be re-measured, since the answer is cached per
class+member in `member_nil_no`, so an early ask from another context pins it.
