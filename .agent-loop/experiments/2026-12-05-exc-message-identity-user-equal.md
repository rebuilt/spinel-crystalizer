# 2026-12-05 — exception message identity + a receiver-defined `equal?` (n282)

Item: `test/exc_message_identity_user_equal.rb` (baselined BUILDFAIL). Five
message reads and two `equal?` calls over values whose Crystal type is a union
(`m : 3`, `SpStr : 3`, `AppErr : 3`, `W : 3`), in a program that defines an
`equal?` of its own.

## Hypotheses and discriminating experiments

1. *Hypothesis: the emitter's `SpStr` slot for the exception message is needed
   to keep Ruby's message identity.* Hand-patched `/tmp/exp/excmsg/p3.cr`
   (property `sp_msg : SpStr?`, a synthesized `initialize(msg : String | SpStr |
   Nil)`, `to_s(io)`/`message` reading it) builds and matches CRuby. But a
   SECOND patch, `/tmp/exp/excmsg/probe.cr`, showed the slot is not what the
   five assertions ask: every failing read is a read of a value Crystal had
   already copied or re-rendered, not of the constructor argument. Chose the
   smaller model — the same one the builtin path (`cr_exc_new_spstr`) already
   uses: pass the snapshot at construction, and make the READS answer the object
   Crystal stored. Consequence recorded below.

2. *Hypothesis: `sp_ident` answers the union `equal?` calls.* Probed
   `crystal run t2.cr`: Crystal narrowing works inside `if x.is_a?(K)` over a
   union `K | Int32`, and `is_a?` with a class the union does NOT contain
   compiles (answers false). So an if/elsif chain, not a `case` (Crystal's Bool
   answers no `responds_to?`/`when`-narrowing for `true`/`false`), is the
   spelling; the else arm is `sp_ident`, i.e. exactly what the emitter shipped
   before, so the arm is answer-preserving for every class that defines no
   `equal?`.

3. *Hypothesis: `Exception#to_s` in Crystal answers the message object.* Probed
   (`t.cr`): `Exception.new("boom").to_s.same?(its.message)` is **false** —
   Crystal renders through `to_s(io)` and builds a fresh String. CRuby returns
   the message object itself, which is what `z.equal?(e.to_s)` observes.

## Change (four pieces, `src/codegen_crystal.c`)

* `cr_exc_user_new_spstr` + its call arm: a USER exception class with no
  `initialize` of its own, constructed with a mutable String, passes
  `(<arg>).to_s` to Crystal's `Exception.new(message : String | Nil)` (the build
  error was `expected argument #1 to 'AppErr.new' to be (String | Nil), not
  SpStr`).
* the synthesized `def message` for a user exception class with no `to_s` of its
  own answers the internal field (`m.nil? ? sp_ruby_class_name(self) : m`)
  instead of `to_s`, so two reads are the same object (Ruby's `Exception#message`
  IS the message object).
* `SpNamedError` gets `def to_s : String` with the same shape (and Ruby's name,
  not `SpNamedError`, for a message-less instance).
* an `equal?` arm for a receiver whose static type is poly/union/union-emitted
  when some program class owns `equal?`: bind receiver then argument, one
  `is_a?(K)` arm per owning class (≤24, else the arm declines), fallback
  `sp_ident`.

## Result

`prog2.cr` builds and `./prog2.bin` is byte-identical to CRuby (`ref.out`,
8 lines). Emission manifest: 269 programs re-hashed (the gated `SpNamedError`
prelude block, the user-exception class bodies, and programs that define
`equal?`); all 269 re-run through the corpus harness — see the commit message
for the verdict counts.

## Residual (recorded, not hidden)

Ruby keeps the very String it was handed: with the snapshot model,
`s = +"x"; e = AppErr.new(s); s << "!"; p e.message` prints `x!` in CRuby and
`x` here. That is the parked mutable-String VALUE/handle model for exception
messages (the builtin path has had the same residual since it landed). The
`p3.cr` slot prototype is the measured unblock: it needs the constructor
synthesis, the `to_s(io)`/`message` reads, and — because `SpStr` is not a
String — the message read's `String?` callers widened as well.

## Verdicts (n282)

`prog2.cr` (the target, re-emitted at HEAD) builds and `./prog2.bin` is
byte-identical to CRuby's `ref.out` (8 lines). Emission manifest: 269 programs
re-hashed, all re-run through the corpus harness:
**250 PASS / 1 DIFF / 18 BUILDFAIL** against the baseline's 247 / 1 / 21 —
0 PASS regressions, 0 new DIFF (the DIFF is the inventoried
`test_case_when_matcher_any_subject`).

Attribution check: `test_env_assoc_argument` / `test_env_rassoc_argument` are
2 of the 3 forward rows, but their emission's ONLY delta is the new
`SpNamedError#to_s` (`classes=0`, no `equal?` def), and deleting that method
from the emitted file leaves a program that still builds and answers CRuby —
so those two were fixed at HEAD by an earlier phase (the ENV mutable-String
surfaces) and are simply not yet reflected in the adopted baseline. This step is
**+1 PASS** (`test_exc_message_identity_user_equal`); the claim line counts the
HEAD total (2,693) and names this so the next adoption does not double-count.
