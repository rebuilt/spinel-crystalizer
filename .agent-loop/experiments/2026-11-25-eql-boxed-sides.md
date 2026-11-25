# 2026-11-25 — `eql?` with a BOXED side: three shapes, two helper gaps (iteration 70)

## Why this item

Phase n95 closed the *helper* half of the boxed-equality family (`sp_eql` and
`sp_ident` now hop `SpValue` then `SpBox`), and n99 closed the `==` seam. Its
commit left two seams, both about `eql?` AT THE CALL SITE, and the driver's
handoff for this iteration still described n95's helper text as unpatched, so
step 0 was a re-check: `git log -S'  a = a.val if a.is_a?(SpBox)'` names
`2033d487d` (n95) — the helpers are done; the call sites are not.

## Step 1 — census (no patch)

* `.agent-loop/corpus/20261125-054408/work`: 2,408 emitted programs.
  `grep -l '\.eql?('` -> 41 files; four pass `"eql?"` as a NAME string to
  `sp_box_send` (`test_io_respond_to_winsize_no_console`,
  `test_nil_answer_user_object`, `test_optional_ivar_equality_hold`,
  `test_singleton_parent_object_poly_dispatch`) and **all four are baselined
  PASS** — they are the arms for a program class that defines `eql?`, so they
  must not move. No emitted line calls `eql?` on an `SpValue`/carrier: the three
  shapes below are refused or crash at build, so the corpus census for THIS item
  is 0 (the same situation as n95's and n99's steps).
* The build-log census confirms it: `grep -l "undefined method 'eql'"
  logs/*.build` -> nothing.
* `grep -rl "eql?" logs/*.emit` -> three programs, all baselined REFUSED and all
  the *union*-receiver refusal (`test_boxed_range_eql`,
  `test_boxed_range_eq_float_range`, `test_hash_range_key`). Those stay refused:
  each then runs `uniq`/a Hash key over a Range, where Ruby's `eql?`-and-`hash`
  semantics are the parked item (measured at the refusal's landing).

## Step 2 — the three shapes, measured at HEAD (`/tmp/exp/inc70`)

`/tmp/exp/inc70/eq4.rb` (13 `eql?`/`==` shapes over a boxed Array carrier: an
array, a Symbol, a Range and a Hash as elements; CRuby's answer recorded in
`ref.out`) refuses at emission, so each shape was isolated:

| probe | Ruby | HEAD emits | HEAD answers |
| --- | --- | --- | --- |
| `s1` `kept.eql?(kept)` (the boxed CARRIER as receiver) | true | `p(kept.eql?(kept))` | BUILDFAIL `undefined method 'eql?' for Array(SpValue)` |
| `s2` `kept[0].eql?(h)` (a boxed ELEMENT read) | true | `sp_unbox_b(kept[0].sp_send("eql?", [sp_box(h)]))` | run-time NoMethodError from `sp_box_send`'s catch-all |
| `s3` `h.eql?(kept[0])` (a boxed ARGUMENT) | true | — | refused: `method 'eql?' is not in the Crystal subset` |

So one Ruby method has three wrong emissions, and every one of the existing
`eql?` arms excludes a boxed side (`!cr_node_is_spvalue(recv) &&
!cr_node_is_spvalue(argv[0])`, and arm 2 additionally `!cr_recv_boxed(recv)`).

## Step 3 — hand-patched helper harness (`harness.cr` from `eqlgen.cr`)

`eqlgen.cr` is an emitted program whose poly-parameter arm already calls
`sp_eql`, so its prelude carries the real helper text. Its body was replaced by
the 12 probe shapes spelled the way the emitter spells them (`kept :
Array(SpValue)`, `sp_box(...)`, `kept[0_i64]`) and the helpers were given the two
changes this item needs:

1. `def sp_eql(a : Array, b) : Bool\n  false\nend` — the typed overload that
   answers "a non-Array operand is not eql?" — unwraps its argument first, so a
   boxed Array beside a bare one compares element-wise;
2. a `Hash`/`Hash` arm with a new `sp_eql_hash` (Ruby's `Hash#eql?` compares the
   same size and, for each pair, the KEY with `eql?` and the VALUE with `eql?`).

Result: **`diff -u want.out got.out` empty — 12/12 shapes byte-identical to
CRuby**, including the two the old helper got wrong.

Negative control (`control.cr`: same file, both changes reverted) isolates each:

* shape 3 (`mklist(1).eql?(kept[0])`) answers **false** instead of true without
  the argument unwrap — Crystal picks `sp_eql(a : Array, b)`;
* `{"a" => 1}.eql?({"a" => 1.0})` answers **true** instead of false without the
  Hash arm (`hp_ctl.bin` vs `hp_ok.bin`, CRuby `false`): the `else` arm's Crystal
  `Hash#==` compares values with `==`, and `1 == 1.0` is true. Both gaps are
  therefore MEASURED, not taste.

## Conclusion / plan

* Emission: one new arm, placed with the equality family (after the `equal?`
  SpValue arm), routing `eql?` to `sp_eql` when either side is a boxed value —
  `cr_node_is_spvalue` (a boxed element read, a boxed argument),
  `cr_recv_boxed`/`cr_recv_pin_kind` (the carrier) — and not claimed when any
  program class defines `eql?` itself (`cr_class_answers_name`, the same guard
  n99 used for `==`: the analyzer kind of a boxed value does not say which class
  the box holds). It must sit before the `sp_send` path (s2) and before the
  generic `method 'eql?' is not in the Crystal subset` refusal (s3).
* Runtime: the two helper changes above, both inside the `uses_eql` block, so
  the manifest delta is only programs that already call `eql?`.
* Expected PASS gain: **0** (the census is empty). This closes one wrong
  run-time answer (s2), one build error (s1) and one refusal that the helper
  answers (s3), i.e. three wrong answers with no corpus program yet — the n95/n99
  precedent, recorded as a 0-status-change step.
* Untouched, deliberately: the union-receiver refusal (the three Range programs
  above) and the four `sp_box_send` `"eql?"` arms (baselined PASS).
