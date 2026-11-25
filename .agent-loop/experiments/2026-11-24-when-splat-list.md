# 2026-11-24 — `when *LIST` (phase n87, iteration 57)

## Question

`case v when *ROLES` refuses with `SplatNode`: Crystal has no splat in a `when`,
so the emitter descends into the splat and refuses. Six corpus programs write
`when *`; one of them (`test/case_when_splat_boxed_subject.rb`, 3 refusals) has
that as its ONLY obstacle. Which lowering reproduces CRuby, and how much of the
list can the emitter claim?

The semantic point the target's own header names: each element's `===` answers
false for a value of ANOTHER class. An `include?` over the subject is therefore
not the lowering — besides changing `Range#===` (cover? vs `===`) and
`Proc#===`/`Regexp#===`, a typed array's `include?` cannot even take the boxed
subject.

## Hypotheses and probes (`/tmp/opencode/exp56`, `/tmp/opencode/exp56b`)

**(a) Is a splat legal in Crystal's `when`?** No:

    when *ROLE_LIST then :role
          ^ Error: unexpected token: "*"

so the splat has to be removed from the emitted `when`, either by splicing its
elements or by lowering the whole `case` to an if-chain.

**(b) `list.any? { |c| c === v }` (an if/elsif chain over one temp).** Built,
byte-identical to CRuby, including the mixed literal + constant + `nil`/Symbol
subject rows. Correct, but it rewrites EVERY clause of the case, so it changes
the emission of cases that have nothing to do with the splat.

**(c) Splice: one `when` condition per element.** Also byte-identical, and the
clause keeps its own lowering: a spliced element is emitted exactly where the
splat stood, so its `===` is Crystal's dispatch on that value, evaluated once, in
source order. Chosen — it is the smaller change and it composes with all three
subject lowerings already in `cr_emit_case` (SpLM/backref chain, nilable-Int with
Range chain, plain `case`), because all three now read the same spliced list.

## What the resolver has to see

`cr_splat_static_elems` (the call-argument splice, n82–n86) reads a literal array
and a write-once local, and peels `.freeze`. Three things the `when` position
needs on top, measured here:

* the target splats CONSTANTS (`ROLES = %w[user assistant].freeze`), which that
  resolver does not follow → `cr_const_init_value` (last `ConstantWriteNode` wins,
  the same rule the constant-widening rungs use);
* the emitted constant is `SpFrz.freeze([...])`, but the resolver reads the AST,
  where the value is still `[...].freeze` → the existing `.freeze` peel suffices;
* an element must be able to stand in the test ALONE (the splice emits it, it does
  not re-read the array), so `cr_splat_elem_pure(g, e, 1)` is the gate, plus a
  type gate.

## Measured gate behaviour (`/tmp/opencode/exp56b/q*.rb`)

| shape | result |
|---|---|
| `LOC = [7, 8]` … `when *LOC` | spliced, output IDENTICAL to CRuby |
| `r = [10, 11]` (write-once local) … `when *r` | spliced, IDENTICAL |
| `LIST = [1, "two", (3..5)]` … `when *LIST` | **refused** — the element is a ParenthesesNode, not a pure element |
| `x = nil` … `when *x` | **refused** (`when *nil` is Ruby's NoMethodError, not "matches nothing") |
| `case Class` / `when *klasses` (`[Q, P]`) | **refused** — element type `TY_CLASS` |
| `when *[/re/]`, `when *rational_list` | **refused** (regexp/rational elements are not pure elements) |

The refusals are the honest outcome: a class VALUE's `===` is Ruby's ancestry
test, which the emitted `SpClassName` shim does not answer, so claiming it would
be a silent wrong answer. The ParenthesesNode row is a knowingly-narrow edge —
`(3..5)` as an element would need the purity and type questions answered through
the parens — and no corpus program writes it (the whole corpus has six `when *`
programs), so it stays refused rather than being widened blind.

## Result

`test/case_when_splat_boxed_subject.rb`: REFUSED → **PASS**, byte-identical to
live CRuby 4.0.9 and to its pinned `.expected`; the emitted clause is
`when "user", "assistant"` / `when 1_i64, 2_i64` / `when 1.5, 2.0` inside the
un-annotated `def kind(v)`, whose parameter Crystal monomorphizes per call site —
so the boxed subject the test's header describes is answered by Crystal's own
dispatch, no helper needed.

Manifest delta: **exactly 1 row** (that program, un-emitted → emitted; 2,382 →
2,383 emitted of 9,159). Every other program's emitted bytes are unchanged, so no
other verdict can move. The other five `when *` programs keep their named
refusals, and the 6-program targeted corpus run reads 2 PASS / 4 REFUSED.

Gate green: `agree=132 refuse=17 diverge=0`, manifest ok, inventory 32 rows clean.
HEAD reads **2,257 PASS / DIFF 32 / EXITDIFF 2 / BUILDFAIL 92 / REFUSED 6,776**.
