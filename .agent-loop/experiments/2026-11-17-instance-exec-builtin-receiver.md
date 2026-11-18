# Item E slice 3 (e): the builtin-receiver rung of instance_exec

## Question
`test/instance_exec_builtin_receiver_method_names` refuses with 8 x "a call to
`length` on a receiver whose class is not statically known" and 1 x "method
'frozen?' is not available on this receiver". Which node is the receiver, and
is the builtin receiver's own method reachable?

## Measurements
Split every line into its own program (`/tmp/exp/ie3e/p1..p5.rb`): each one
emits with `unsupported=0`, so the refusal is an interaction, not a per-line
shape.

`p2` (`def length = 99; p "abc".instance_eval { length }`) emits;
`pe` (`def length = 99; h={k:1}; p "abc".instance_exec(5, **h) { |a,k:1| length }`)
refuses. Bisect: the `**h` AssocSplat is what changes it (`pf` with a literal
`k: 1` key emits). `pg` (same shape without `def length`) emits, so
`cr_any_method_named("length")` is the gate.

A debug print in the `length` arm of `cr_translate_name`:
```
DBGLEN id=26 recv=27 rt=50 kind=134 line=3   (rt=TY_POLY, kind=NK_SelfNode)
```
`--dump-ast` shows node 26 is a bare `CallNode receiver -1`, so the ANALYZER
inserts the `self` receiver (id 27) for a receiverless call, and types that
`self` POLY — it does not carry the `instance_exec` rebinding. The emitted call
then lands on a receiver the arm cannot type.

Second measurement: `p6` (`def length = 99; p [[1,2],"abc"].each { |x| p x.length }`)
also refuses twice, for the same gate: a top-level `def length` makes
`cr_any_method_named` true for a genuinely poly receiver. Probed in CRuby:
`def length = 99; [1,2].length` answers 2 and `"abc".length` 3 — a top-level
def is Object's PRIVATE method and never wins over a receiver's own method.

## Conclusion
Two pieces, both needed for the one program:
1. a SelfNode receiver inside a rebinding block must report the CALL'S receiver
   kind (`self_subst_ty`), not the analyzer's POLY;
2. the `length` rename's shadowing gate must ask for a CLASS instance method of
   the name, not any method anywhere (`cr_any_instance_method_named`).

Landed both: emission delta exactly one program, target byte-identical to CRuby,
family subset 23/123 -> 24/122, gate green.
