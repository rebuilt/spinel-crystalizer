# Iteration 384: `succ` on a yield whose blocks answer a Symbol is refused (1 BUILDFAIL→REFUSED)

## Hypothesis

`def succ_of = yield.succ; p succ_of { 5 }; p succ_of { :a }` fails with
`undefined method 'succ' for Symbol`. Crystal specializes an unannotated method
per call site, so the `:a` block builds a `Symbol#succ` specialization — and
Crystal cannot create symbols at run time (`"You can't dynamically create
symbols"`). The existing Symbol#succ refusal only fires when the RECEIVER's
analyzer type is `TY_SYMBOL`; a `yield` receiver is poly, so it never fires.

## Experiment

A new `cr_yield_answers_symbol(g, scope)` scans the blocks passed to a call of
the enclosing method and answers 1 when one of them ends in a Symbol (a
`SymbolNode` tail or a `TY_SYMBOL` tail). The `succ` arm then refuses a
`yield.succ` whose blocks answer a Symbol, by name.

## Result

Manifest delta is exactly one program: `test_yield_receiver_builtin_succ_symbol`
BUILDFAIL→**REFUSED** at the `succ` line. No PASS change, no regression, no new
DIFF.

Full gate: `JOBS=12 bash scripts/crystal_agent_gate.sh` → GATE: green.

## Conclusion

A yield receiver's succ is refused when a block at any call site answers a
Symbol; an Integer/String-only `yield.succ` keeps its existing emission.

Expected at HEAD: PASS 1,262, DIFF 66, BUILDFAIL 290, REFUSED 6,319.
