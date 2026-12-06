# 2026-12-06 — `hash` in `cr_builtin_ok`: measured and REVERTED (n298 reconciliation)

## Hypothesis

The n296/n297 frontier census calls `hash` the first UNPARKED name in the
456-program `method 'X' is not in the Crystal subset` bucket: 7 programs whose
ONLY distinct obstacle is `method 'hash' is not in the Crystal subset`, and —
the fact that made it look affordable — none of the 7 prints a raw hash VALUE,
so CRuby's `ext/intern.c` hash function would not be the prerequisite. The
cheapest spelling of that rung is one string in the `cr_builtin_ok` name
allowlist (`src/codegen_crystal.c:21992`, beside `"step"`), because Crystal
answers `x.hash` for every receiver kind.

That one-line edit was already sitting UNCOMMITTED in the working tree at the
start of this reconciliation turn (with the 7-program manifest delta that
follows from it). This note is the measurement that decided it.

## Discriminating measurement

The emission delta is exactly those 7 programs (all REFUSED at HEAD, so no
baselined PASS can move — the manifest diff is 7 `-` rows becoming 7 hashed
rows, nothing else). So the whole question is what the 7 become:

```sh
make -j"$(nproc)" bin/spinel              # rc=0; bin mtime 07:38:45 > src 07:37:30
bin/spinel --target crystal test/uniq_user_eql_hash.rb -S   # 55,748 bytes, emits
printf '%s\n' test/boxed_struct_hash_agrees.rb test/env_full_surface.rb \
  test/float_negative_zero_hash.rb test/hash_reader_dispatch.rb \
  test/poly_array_uniq_bang_dups.rb test/sym_to_s_hash_key.rb \
  test/uniq_user_eql_hash.rb > /tmp/opencode/hash7.txt
bash scripts/crystal_corpus.sh /tmp/opencode/hash7.txt /tmp/opencode/hash7 7
```

Verdict against live CRuby 4.0.9 (the corpus oracle), 7 programs:

| program | verdict | measured cause |
| --- | --- | --- |
| `test_float_negative_zero_hash` | **PASS** | CRuby answers `true` for `(-0.0).hash == (0.0).hash` and so does the emitted `.hash` — the ONE arm the name buys |
| `test_uniq_user_eql_hash` | DIFF | last line `false` → `true`: `Array#uniq` must dedupe by the USER's `eql?`+`hash` pair; Crystal's `Hash` uses `hash(hasher)`+`==` (`sp_uniq_eql`/`sp_uniq_ident` are the existing shape) |
| `test_boxed_struct_hash_agrees` | DIFF | lines 1–2 `true` → `false`: a Struct read out of a mixed Array must hash like the typed one — the boxed-element/union-member seam (parked) |
| `test_hash_reader_dispatch` | DIFF | output truncates after 2 lines: `Unhandled exception: no implicit conversion of nil into Integer (TypeError)` where CRuby prints `nil` / `9` / `true` — a program `attr_reader :hash` / `def hash = @k * 2` is not dispatched |
| `test_sym_to_s_hash_key` | DIFF | output EMPTY: `Unhandled exception: Missing hash key: "gamma" (KeyError)` — the String key built from `Symbol#to_s` does not find its entry (a content-vs-handle key lookup, not a hash NUMBER) |
| `test_env_full_surface` | BUILDFAIL | `wrong number of arguments for 'ENV.fetch' (given 0, expected 1..2)` — `ENV.hash` was never the blocker reached; `hash` only unmasked the next obstacle |
| `test_poly_array_uniq_bang_dups` | BUILDFAIL | `undefined local variable or method '__spubn1' for top-level` — an EMITTER bug in the `uniq!` value-position temp, independent of `hash` |

## Conclusion — REVERTED

**1 PASS for 4 new DIFFs and 2 new BUILDFAILs.** Four DIFFs is four hidden
divergences added to the ledger for one PASS, and the contract forbids landing
them (`crystal_diff_inventory.sh` would need four new structural rows). The
census fact "no program prints a raw hash number" is TRUE but not sufficient:
what breaks each program is the *dispatch and identity* around `hash` — the
user's `eql?`+`hash` pair for `uniq`, a user `hash` reader, a String key built
from `Symbol#to_s`, the boxed Struct — plus two programs whose `hash` obstacle
was hiding an unrelated seam (an `ENV.fetch` arity, and the `__spubn1` emitter
bug). A name-allowlist entry grants the call on EVERY receiver kind at once, so
it cannot be narrowed to the one program that works.

Reverted: `git checkout -- src/codegen_crystal.c test/crystal_emission_manifest.txt`,
rebuilt (bin 07:59:51 > src 07:58:35), and `test/uniq_user_eql_hash.rb` refuses
again by name (`method 'hash' is not in the Crystal subset`); manifest back to
2,867 emitted / 6,292 refused, tree clean at `091bcf048`.

## What the bucket is actually worth, per member

- `float_negative_zero_hash` — the only clean one, and its arm is NOT the name:
  a Bool-position `==` between two Float `hash` reads (or a static `true` fold for
  the literal `-0.0`/`0.0` pair) reaches it without granting `hash` anywhere else.
- `uniq_user_eql_hash` + `poly_array_uniq_bang_dups` — one rung together:
  `Array#uniq`/`uniq!` keyed by the user's `eql?`+`hash` pair, reading the
  existing `sp_uniq_ident`/`sp_uniq_eql` first. `poly_array_uniq_bang_dups`
  additionally needs the `__spubn1` temp defect fixed, which is worth fixing on
  its own (an emitter bug, reachable without `hash`).
- `sym_to_s_hash_key` — a String key built from `Symbol#to_s` must find the entry
  inserted under a String key (content lookup); investigate whether a SpStr
  handle is being used as the key.
- `hash_reader_dispatch` — `x.hash` must call the program's own method, beside
  n658's `def hash(hasher); hasher.int(hash); end` synthesis.
- `boxed_struct_hash_agrees` — parked (emitted-union member list / boxed-element
  forwarding).
- `env_full_surface` — not a `hash` program at heart: `ENV.fetch` with no args.

A program that PRINTS `x.hash` stays out of reach until CRuby's `ext/intern.c`
hash function is modelled. Do not re-try the name allowlist.
