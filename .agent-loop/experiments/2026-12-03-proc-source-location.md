# Proc#source_location from the literal's own node (iteration 29, phase n215)

## Hypothesis

`test/proc_source_location.rb` (`->(x) { x }.source_location`) and
`test/proc_source_location_var.rb` (`a = ->(x) { x }; a.source_location`, plus
`b = proc { 1 }`) are refused only on the lambda/proc refusal. Ruby answers the
literal's `[file, line]` start, a compile-time fact the emitter already carries
as every node's `node_line` / `node_file` (the pair `cr_rb_bt_frame` uses), so no
Proc value has to exist. Both tests assert STRUCTURE only
(`class`, `length`, `[0].class`, `[1].class`, `is_a?(Array)`).

## Probe

```
$ SPINEL_CRYSTAL_WHYS=1 bin/spinel --target crystal test/proc_source_location.rb -S
spinel-crystal-why: a lambda/proc (`-> {}` / `lambda` / `proc`)
$ SPINEL_CRYSTAL_WHYS=1 bin/spinel --target crystal test/proc_source_location_var.rb -S
spinel-crystal-why: a lambda/proc (`-> {}` / `lambda` / `proc`)
spinel-crystal-why: method 'proc' is not in the Crystal subset
```
(the second reason is the allowlist arm for the `proc` CALL, which the intro pin
bypasses once it claims the literal).

## Plan

- Fold `source_location` in `cr_emit_proc_intro_call` (zero args, no block, no
  safe nav) to `["<file>", <line>_i64]`, from the intro-pinned literal, the
  value-pinned literal (`cr_proc_call_target`) or an INLINE literal where it
  stands (peeling parentheses only — a conditional receiver answers the branch
  taken, so it keeps the refusal).
- Accept the read in `cr_proc_intro_read_ok` beside `arity`/`lambda?`, and add
  the name to `cr_scan_proc_intro`'s "program defines it" stand-down list.
- A program-defined `source_location` stands the fold down
  (`cr_any_method_named`).

## Result

Implemented as planned, plus one measured correction. An intro-claimed
LAMBDA value had no `nil` spelling in `cr_emit_expr` (only the `proc { }` CALL
form had one in `cr_emit_call`), so `a = ->(x) { x }` was refused at the
LambdaNode default arm. Adding the `nil` arm exposed TWO programs whose literals
the scan had pinned with every read DEAD: `test_proc_compose_gc` and
`test_i920` use `(a >> b).call`, and the analyzer lowers the composition
operands beside the emitted call, so `cr_node_live` calls their reads orphans.
Emitting those literals as `nil` made both BUILDFAIL. The arm is therefore gated
on a new `proc_intro_live` set (a literal with at least one LIVE accepted read);
an all-dead pin keeps the default refusal. `test_proc_compose_gc` and
`test_i920` stayed REFUSED, and no other program moved.

Measurement over the 875 corpus programs that mention `lambda`/`proc`/
`Proc.new` (a superset of the usual 754): **73 PASS / 795 REFUSED / 5 BUILDFAIL
/ 2 EXITDIFF**. Against the adopted baseline the only transitions are the two
targets REFUSED→PASS plus the unadopted n212/n213/n214 steps; 0 PASS
regressions, no new DIFF, no REFUSED→BUILDFAIL exposure. The six other corpus
programs mentioning `source_location` were re-run too and are unchanged.

Manifest delta is exactly the two targets (2,664 → 2,666 emitted of 9,159).
Counts at HEAD: **2,514 PASS / DIFF 34 / EXITDIFF 2 / BUILDFAIL 116 / REFUSED
6,493**.
