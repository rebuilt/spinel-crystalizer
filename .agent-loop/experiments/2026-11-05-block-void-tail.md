# A block whose value is built from a raise-only call answers nil (1 BUILDFAIL→PASS)

Date: 2026-11-05 (iteration 675)
Item: `STATE.md` frontier (9), the BUILDFAIL frontier — the survey's
`can't infer block return type` (`test_raise_only_method_more_positions`).

## First measurement

`class Migration; def version = raise(NotImplementedError, "subclass"); end` is
typed VOID (every path raises), and

```ruby
ms = [Migration.new()]
attempt("boxed") { p(ms.map { |mm| mm.version.size + 1 }) }
```

emitted `ms.map() do |mm| mm.version().size() + 1_i64 end`. Crystal gives
`version` the `NoReturn` type, so the block has no inferable return type:
`can't infer block return type`. Ruby never reaches the block's value (the call
raises), so any concrete type is faithful.

## Change

* `cr_subtree_has_void_call`: a whole-subtree scan (single refs AND array
  children) for a CallNode whose analyzer type is TY_VOID.
* `cr_emit_block`: when the block's TAIL contains such a call, a trailing `nil`
  statement is emitted, so the block's value type is Nil. The rescue shapes are
  EXCLUDED (`RescueModifierNode`/`RescueNode` in the tail): a tail that is a
  rescue answers the rescue's value, and appending nil there regressed
  `test_block_body_rescue` and `test_block_tail_rescue_modifier` in the first
  measurement (both restored).

## Validation

* `test_raise_only_method_more_positions` is byte-identical to CRuby (all eight
  `…: subclass` lines).
* Manifest delta 12 programs; all were emitted and run: 10 PASS, 1 EXITDIFF (its
  baseline status) and exactly one transition — the target
  **BUILDFAIL→PASS** — with **0 PASS regressions**.
* Gate green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2).

Counts at HEAD: **PASS 1,583 expected / DIFF 32 / EXITDIFF 2 / BUILDFAIL 276
expected / REFUSED 7,266**. No inventory row (the target was a BUILDFAIL).
