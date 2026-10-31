# Iteration 366: a constant hash filled inside a block pins K/V from its first store (+1 PASS)

## Hypothesis

`TBL = {}` followed by `"abc".each_char.with_index { |ch, i| TBL[ch] = i }` emitted
`TBL = Hash(SpValue, SpValue).new`, so every read answered `SpValue` and
`acc * base + TBL[ch]` was
`expected argument #1 to 'Int64#+' to be …, not SpValue`. The analyzer types a
constant's empty-hash literal from stores in the SAME scope, so a direct store
(`T2 = {}; T2["a"] = 1`) already emits `Hash(String, Int64).new`, but a store
inside a BLOCK is not propagated and the constant stays boxed.

## Experiments

1. Emission confirmed the split: `T2 = Hash(String, Int64).new` for the direct
   store, `TBL = Hash(SpValue, SpValue).new` for the block store, and the read
   `TBL[sp_box(ch)]? || SpValue.new(nil)`.
2. A constant declaration cannot carry a type annotation in Crystal
   (`TBL : Hash(String, Int64) = …` is `unexpected token: ":"`), but
   `Hash(K, V).new` spells the type itself, so the pinned form is
   `TBL = Hash(String, Int64).new`.
3. The declaration alone is not enough: `cr_bare_empty_value` (which the read
   and store arms consult through `cr_empty_literal_kind`) would still answer
   "boxed hash" from the initializer, and reads would keep boxing their key.
   The read side now follows the same first-store pin, so the declaration and
   every access agree.
4. A sibling probe (`A = []; each { |x| A << x }; p A[0] + 1`) already works:
   the boxed Array carrier answers arithmetic through `sp_add_any`, so only the
   hash key boxing needed the pin.

## Result

Manifest delta is exactly one program: `test/issue_2879.rb` BUILDFAIL→**PASS**,
byte-identical to CRuby on all 24 lines (the lookup table, the second constant
hash and the direct-store sibling). No regressions, no new DIFF.

Full gate: `JOBS=12 bash scripts/crystal_agent_gate.sh` → GATE: green.

## Conclusion

A constant empty hash whose stores live inside a block is declared from its
first `C[k] = v` store, exactly like the local and ivar first-binding pins.
Expected at HEAD: PASS 1,252, DIFF 66, BUILDFAIL 305, REFUSED 6,314.
