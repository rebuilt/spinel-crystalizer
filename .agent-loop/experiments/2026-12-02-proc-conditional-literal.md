# A proc/lambda literal chosen by a CONDITIONAL (phase n212)

## Hypothesis

`pr = f ? lambda { |s| s + "!" } : lambda { |s| s + "?" }` keeps both literals
unpinned: `cr_scan_proc_literals`'s binding path asks `cr_proc_lit_block` of the
write's VALUE, an `IfNode`, which answers -1, so the `lambda` name then hits the
Crystal-subset allowlist. The USE side (`&pr` lowered into a real block whose
body calls `pr.call`) already works, so pinning every branch literal should be
enough.

## Measurements

`bin/spinel --target crystal test/block_arg_one_of_two_lambdas.rb -S` at the
n211 HEAD:

    spinel-crystal-why: method 'lambda' is not in the Crystal subset   (x2)

which is the same first obstacle as the sibling shapes:

    _logic             method 'lambda' (AndNode/OrNode value)
    _case              method 'lambda' (CaseNode value)
    _case_in           pattern matching (`case ... in ...`) -> a different rung
    _begin             method 'lambda' (BeginNode + RescueNode value)
    _rescue_modifier   method 'lambda' (RescueModifierNode value)

Rewriting the `_logic`, `_case`, `_begin` and `_rescue_modifier` programs'
conditional by hand into a ternary (a shape the pin now accepts) emitted and ran
byte-identically to CRuby, so the conditional SHAPE is the only blocker for those
four and not for `_case_in` (pattern matching) or `_logic` (the emitted
`(f && p1) || p2` has Crystal's static type `Bool | Proc`, so `pr.call` cannot
compile: that shape needs an if-expression rewrite of the operator tree and was
left refused).

## Change

* `cr_cond_branch_tail` answers the value a statement sequence yields (its last
  statement, through `else`/parentheses bodies).
* `cr_proc_cond_branch` validates one branch: a proc literal the pin accepts,
  with ONE flavour and ONE arity shared by every branch.
* `cr_proc_cond_collect` walks `IfNode` (then/elsif/else, requiring an else),
  `CaseNode`/`CaseMatchNode` (every when/in body + the else), `BeginNode` (the
  else or the body, plus every `rescue` clause) and `RescueModifierNode`.
* `cr_proc_write_for` answers the conditional write for any of its pinned
  branch literals, so `cr_proc_param_spell` and `cr_emit_proc_literal` use the
  same `wid` the single-literal shape uses.
* `cr_scan_proc_literals`'s binding path pins every collected branch literal and
  asks the body/uses questions once per literal.

## Result

Manifest delta is exactly the four targets (no other corpus program has a
conditional proc-literal write), and all four go REFUSED→PASS byte-identically:

    test_block_arg_one_of_two_lambdas
    test_block_arg_one_of_two_lambdas_begin
    test_block_arg_one_of_two_lambdas_case
    test_block_arg_one_of_two_lambdas_rescue_modifier

A 6-program targeted corpus run reports 4 PASS / 2 REFUSED (the two above).
Gate green: inventory 34 rows / 0 fixable, difference ledger agree=177 refuse=18
diverge=0.

HEAD expects **2,510 PASS / DIFF 34 / EXITDIFF 2 / BUILDFAIL 116 / REFUSED
6,497** (2,662 emitted of 9,159).

## Recorded next seam

`test_block_arg_one_of_two_lambdas_logic` (`pr = (f && p1) || p2`) needs the
operator tree rewritten into an if-expression (Crystal types the `&&`/`||`
result `Bool | Proc`), which is a separate emission rung.

## Frontier measured for the next item (same turn)

`scripts/crystal_obstacle_survey.sh /tmp/proc-cands.txt` over the 754 corpus
programs that mention `lambda`/`proc`/`Proc.new` (701 refused, 154
sole-obstacle):

    159  method 'X' is not in the Crystal subset
     88  an instance variable with a poly/unknown type
     78  a lambda/proc (`-> {}` / `lambda` / `proc`)
     64  a yielding method in a program with a call on a poly (union) receiver

    sole-obstacle:  73  method 'X' is not in the Crystal subset
                    40  a lambda/proc (`-> {}` / `lambda` / `proc`)

Spelling the `X` out: `method 'proc'` is the FIRST obstacle of 291 programs and
`method 'lambda'` of 22; `block_given?` (39 first) is never a SOLE obstacle, so
it is not a rung. 40 programs have `method 'proc' is not in the Crystal subset`
as their ONLY obstacle — pinnable, per the following shape counts: 29 use
`.call`, 20 define methods, 9 put a `return` inside the proc body (a permanent
refusal: the non-local return), 3 use `lambda`.
