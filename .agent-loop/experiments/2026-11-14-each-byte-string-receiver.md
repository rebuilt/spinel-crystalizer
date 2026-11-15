# 2026-11-14 — `String#each_byte` on a definite String / SpStr receiver

## Question

The driver's sized item: exactly two corpus programs whose ENTIRE why-set is
`spinel-crystal-why: method 'each_byte' is not in the Crystal subset`
(`test/int_to_enum_times`, `test/string_iter_yield_inlined`), both `REFUSED` in
the baseline. Can the whole rung be the emitter arm alone, reusing the
`sp_each_byte` / `sp_each_byte_iter` pair already in the prelude (iteration 13's
`bytes`-with-a-block arm and the poly-dispatch arm)?

## Hypotheses to discriminate

1. `sp_each_byte(x : String) : Array(Int64)` (blockless, chained) answers
   Ruby's element TYPE — not Crystal's `UInt8` — so `sum`/`==`/`<<`-into-a-shared-
   Array behave like Ruby (iteration 12's `String#bytes` lesson).
2. `sp_each_byte_iter(x, &)` yields `to_i64` and answers `x`, which is Ruby's
   `each_byte` value (the receiver), so NO `tap` wrap is needed in value
   position; a `break` in the block still answers its value because Crystal's
   `break` is the value of the yielding call.
3. The blockless BARE form (Ruby's Enumerator) must stay refused; only the
   CHAIN position (`cr_cp_chain_value`) is claimable, where the materialized
   Array is what the chain reads.

## Commands and results

```sh
SPINEL_CRYSTAL_WHYS=1 bin/spinel --target crystal test/int_to_enum_times.rb -S
  -> one why line: method 'each_byte' is not in the Crystal subset  (unsupported=1)
SPINEL_CRYSTAL_WHYS=1 bin/spinel --target crystal test/string_iter_yield_inlined.rb -S
  -> the same single why line (classes=1 methods=5 poly_sites=5 unsupported=1)
```

After the arm (`src/codegen_crystal.c`, beside the `codepoints`/
`each_codepoint` arm, gated on a `TY_STRING`/`cr_value_is_spstr`/
`cr_read_is_spstr` receiver, no program-defined `each_byte`, and
`block >= 0 || cr_cp_chain_value`):

```sh
bash scripts/crystal_emission_manifest.sh generate
  -> emitted 2,122 -> 2,125; diff is EXACTLY three `-` -> hash lines:
     test_container_loop_root, test_int_to_enum_times,
     test_string_iter_yield_inlined
```

Per the loop's measurement fact, a REFUSED program is absent from the manifest,
so those three `-` lines are the whole proof that nothing else can move. The
emitted text confirms both arms:

```
p(sp_each_byte("abc").to_a())                                # int_to_enum_times
sp_each_byte_iter(@s) do |bt__bp4Word_9each_code_4| ... end   # iter_yield_inlined
```

```sh
printf '%s\n' test/container_loop_root.rb test/int_to_enum_times.rb \
              test/string_iter_yield_inlined.rb > /tmp/…/subset2.txt
bash scripts/crystal_corpus.sh /tmp/…/subset2.txt /tmp/…/subset2 3
  -> PASS 3 / 3   (byte-identical to live CRuby 4.0.9, statuses match)
```

## Conclusion

All three hypotheses hold. The rung is emitter-only: **3 REFUSED→PASS**
(`test_container_loop_root` is a THIRD gain the sizing did not name. Checked
directly: with the pre-change binary rebuilt (`git stash push src/codegen_crystal.c`
+ `make bin/spinel`), its why-set is ALSO exactly
`unsupported=1` / `method 'each_byte' is not in the Crystal subset`, so the
"exactly two" was an undercount of the survey, not a shallow reading — the
`each_byte` siting there is `make_chars.each_byte do |b| … end` over a method's
String answer). Emitted 2,122 →
2,125, nothing else re-emitted, no new DIFF, gate green. Counts at HEAD move
**PASS 1,979 → 1,982**, REFUSED 7,037 → 7,034, BUILDFAIL unchanged at 109.

Not claimed (stays an honest refusal): the BARE blockless `each_byte` (Ruby's
Enumerator value), a receiver that is not provably a String/SpStr (the poly arm
already owns those), and every program that defines `each_byte` itself.
