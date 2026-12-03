# The `frozen?` family: what the sole-obstacle set actually needs

Iteration 33 of the 2026-12-03 run, phase n219.

## The measured set

Iteration 32's handoff named the `frozen?` bucket (~19 sole-obstacle programs
from the histogram). Rebuilding the histogram over the corpus list
(`SPINEL_CRYSTAL_WHYS=1`, 9,159 programs) gives exactly **11** programs whose
ONLY obstacle is `method 'frozen?' is not available on this receiver`:

```
test/boxed_encoding_symbol_name.rb      test/share_poly_passthrough_literal.rb
test/boxed_matchdata_string.rb          test/share_strings_fetch_block_key.rb
test/class_value_own_name_dispatch.rb   test/share_strings_hash_key.rb
test/clone_freeze_order.rb              test/env_frozen_reads.rb
test/dispatch_raise_arms_fallback_param.rb  test/env_pair_frozen_reads.rb
test/frozen_string_literal_pragma.rb
```

The ~19 count included programs under `test/share/`, `test/share/verify/` and
`test/analysis-forms/`, none of which the corpus list contains
(`scripts/crystal_corpus_list.sh` is `test/*.rb` only).

## Split by what each program needs

- **(a) an unfrozen String Ruby BUILT** — `test/frozen_string_literal_pragma`
  (an interpolated literal, `"abc".dup`, `:sym.to_s.dup`, `42.to_s`) and the
  `t`/`s` reads of `test/share_strings_hash_key` (a `+"..."` handle never
  frozen). This is static: no runtime bit is needed.
- **(b) a String KEY of a String-keyed Hash** — the `h.keys[0]` reads of
  `test/share_strings_hash_key`. Ruby dups and freezes a String key as it is
  stored, so the element is frozen; also static.
- **(c) a boxed/POLY receiver** — `boxed_encoding_symbol_name` (`Int64 |
  SpEncoding` / `Int64 | Symbol` `.name`), `boxed_matchdata_string`
  (`Int64 | MatchData | Nil` `.string`). Measured: answering the frozen? read
  lets the call reach Crystal and the build then fails on the UNION itself
  (`undefined method 'name' for Int64`). Needs the parked union-member dispatch.
- **(d) a class value's `name`** — `class_value_own_name_dispatch` runs with
  empty ARGV (Plain#name, frozen) but the same expression on a `Store` value
  answers its own `self.name` (`"store!"`, unfrozen). Unsound without an
  override proof, so it stays refused.
- **(e) a parameter whose frozen state comes from the caller** —
  `dispatch_raise_arms_fallback_param`, `share_poly_passthrough_literal`,
  `share_strings_fetch_block_key`, and the clone `c`/`d` of
  `clone_freeze_order` (whose write is the analyzer's safe-navigation
  lowering — an `IfNode` nested inside another `IfNode` with a BOOL temp
  predicate — so a simple "local's single write" walk does not reach the clone).
- **(f) ENV's frozen values/pairs** — `env_frozen_reads` (20 reads) and
  `env_pair_frozen_reads` (assoc keeps a frozen value, rassoc copies the key,
  the fallbacks keep their own bit). A separate rung.

## What was landed

1. `cr_str_fresh_unfrozen`: an interpolated literal, `dup`, `+@` on a String,
   and `to_s` on an Integer/Float/Symbol/Rational/Complex are unfrozen. Probed
   against CRuby 4.0.9: `nil.to_s`/`true.to_s`/`false.to_s` are FROZEN (the
   first version listed TY_NIL/TY_BOOL and the probe caught it), and `+@` on a
   mutable String answers the receiver but still unfrozen.
2. The local arm follows a **proven-unfrozen** write (previously only a proven
   frozen one) when the program has no `freeze` call at all, so nothing can
   freeze the value after the write.
3. `cr_str_hash_keys_elem`: an element read of `.keys` on a String-keyed Hash
   is a frozen String.
4. `cr_str_name_frozen`: `Symbol#name`/`Encoding#name` are frozen, for a
   non-POLY receiver and a program that defines no `name` of its own.
5. `__FILE__` answers from the file's pragma.
6. The bare-call tail walk now follows `scope_ret_param`: a method the analyzer
   proves answers a parameter unchanged hands on the caller's own object.
   This also FIXES A LATENT wrong answer: `def s(x) = x` with a frozen argument
   previously answered false through the TY_STRBUF arm.

## Measured

- 471-program subset (every top-level program mentioning `frozen?` or a
  `freeze` call): **2 gains**
  (`test_frozen_string_literal_pragma`, `test_share_strings_hash_key`),
  **0 PASS regressions, 0 new DIFF**.
- Manifest delta 3 programs: the two gains plus `test_nil_object_dup_clone`,
  whose two `…dup.frozen?` reads now answer the static false instead of a
  registry lookup (verified PASS, same output).
- `test_object_new_sentinel` also reads PASS; that is iteration n217's
  `Object.new` gain, not this rung.

## Reverted after measurement

- The `name`/`string` arms for POLY receivers (`cr_str_maybe_matchdata`, the
  mixed-literal element path): they turned two REFUSED programs into
  BUILDFAILs on the union dispatch (see (c)). Restricted to non-POLY receivers.
- A local clone-flag walk for `clone_freeze_order`: its write is the analyzer's
  nested safe-navigation lowering, not a single `clone` call; the flag is not
  reachable with a local walk, and the copy would need a "never mutated" proof
  anyway.
- A guard that stopped the TY_STRBUF bare-call arm when the tail is a bare
  local: it regressed `test_straight_line_append_accumulator` PASS→REFUSED
  (caught by the 471-program run), because a String-building method's tail
  local is exactly that shape. `scope_ret_param` answers the real argument case
  before that arm, so the guard was unnecessary.
