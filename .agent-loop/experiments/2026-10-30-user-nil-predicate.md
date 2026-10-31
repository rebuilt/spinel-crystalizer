# A user class that defines `nil?` (iteration 322)

## Hypothesis

Ruby lets a class own `nil?` (a null object answers true, an ordinary object
false). Crystal's `nil?` is a PSEUDO-method — `def nil?` is a hard build error
("'nil?' is a pseudo-method and can't be redefined"), which is what kept
`test_poly_user_nil_predicate` and `test_nil_answer_user_object` BUILDFAIL.
Plan: emit the definition as `sp_nil_pred_user`, route `.nil?` through an
overload set `sp_nil_pred` (Nil → true, each owning class → its own method,
everything else → false), which Crystal resolves across a union receiver.

## Experiment 1 — does Crystal multi-dispatch a union across these overloads?

`/tmp/exp/nilpred/ov.cr`: `Nil`, generic, `A`, `B` overloads; `A | Nil` answers
true/true, `B | Array | String | Nil` answers false/false/true. **Yes** — the
specific arm wins per union member.

## Experiment 2 — the definition and call sites compile

`test_poly_user_nil_predicate` emitted with the rename + `sp_nil_pred(recv)`
compiles, but `def label(u); return "missing" if u.nil?; u.name; end` then fails
to build: `undefined method 'name' for Nil`. A helper call does NOT narrow `u`,
while `u.nil?` does. So the guard must keep a tag test.

## Experiment 3 — where the narrowing and the dispatch can coexist

- `if u.nil? || sp_nil_pred(u)` — **crashes the Crystal compiler**
  (`BUG: trying to downcast NoReturn <- Nil`) for the `label(nil)`
  specialization: `u` is statically Nil, so the tag test folds to true and the
  short-circuit's right arm is unreachable.
- `if sp_nil_pred(u) || u.nil?` — compiles in a reduced probe, but crashes the
  same way inside this program (the whole program's `label(nil)`).
- Two SEQUENTIAL guards — `if u.nil?; return; end; if sp_nil_pred(u); return;
  end` — compiles, narrows, and the hand-patched whole program is byte-identical
  to CRuby. That is the shape the emitter now writes for a guard whose body is a
  single `return`/`next`/`break` (a duplicated non-jump body could run twice,
  so only a control-transferring body is split).
- Value/predicate positions that are not that guard keep
  `(sp_nil_pred(x) || x.nil?)`, which keeps the tag test last so Crystal's flow
  typing still sees it.

## Result

Manifest delta is exactly two programs. `test_poly_user_nil_predicate`
BUILDFAIL→**PASS** (targeted 5-program run: 1 PASS, 1 BUILDFAIL, 3 REFUSED,
unchanged for the other four). `test_nil_answer_user_object` stays BUILDFAIL,
now on the next gap behind the idiom (`b.eql?`/`b.hash`/`b.frozen?` on a
nilable receiver — Ruby answers them for nil, Crystal has no method on Nil),
which is the "call on a nilable receiver" family, not this pin. No new DIFF, no
inventory change. Expected at HEAD: **PASS 1,222**, BUILDFAIL 346.
