# 2026-10-25 — Symbol ranges / Symbol#succ are impossible in Crystal

- Date: 2026-10-25 (iteration 40)
- Survey cluster: `undefined method 'succ' for Symbol` (3 BUILDFAILs:
  `test_symbol_range_enum`, `test_symbol_string_methods`,
  `test_yield_receiver_builtin_succ_symbol`).
- Hypothesis: one lowering (String range mapped back to symbols) fixes it.
- Cheapest discriminating test: emit/build each, then probe Crystal's Symbol API.

## Evidence

The emitted `(:a..:e).to_a` is a native Crystal `Range(Symbol)`. Crystal's
`Range#each` calls `current.succ`, and `Symbol` has no `succ`. The plan — lower
the range to `("a".."e").map(&.to_sym)` — fails too: **Crystal 1.21 has no
dynamic symbol creation at all**. `String#to_sym`, `String#to_symbol` and
`Symbol.new` are all undefined; `symbol.cr` states "You can't dynamically create
symbols. When you compile your program, each symbol gets assigned a unique
number." So `(:a..:e).to_a` (which must mint :b..:e) and `Symbol#succ` (:a -> :b)
cannot be represented, no matter the lowering.

## Change

Refuse both shapes by name at the Ruby line (the honest M3 outcome):

- a **literal Symbol range** receiver of an enumerating method (`to_a`, `each`,
  `map`, `select`, `first`, `step`, ...) — `include?`/`cover?` keep the native
  path (they compare without minting a symbol);
- `Symbol#succ` on a statically-Symbol receiver.

A `succ` on a POLY receiver was tried too and reverted: it turned the baselined
PASS `test_yield_receiver_builtin_succ` into a refusal (the receiver may be an
Integer, where `succ` works), a regression.

## Result

- `test_symbol_range_enum` BUILDFAIL → **REFUSED**
- `test_symbol_string_methods` BUILDFAIL → **REFUSED**
- `test_yield_receiver_builtin_succ_symbol` stays BUILDFAIL (its `yield.succ`
  receiver is poly; the second line needs :a.succ anyway)
- Control `test_yield_receiver_builtin_succ` (PASS) stays PASS.
- Manifest changed for exactly the two refused programs.

## Follow-up

`test_yield_receiver_builtin_succ_symbol` needs a dynamic-symbol representation
(the C backend interns symbols at run time); that is a runtime value-model
change, not an emitter arm.
