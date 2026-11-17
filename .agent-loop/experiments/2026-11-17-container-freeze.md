# Container `freeze`, and the store sites that must then raise

Date: 2026-11-17 (driver iteration 4)

## Question

`test/frozen_mutation_arg_eval_order` is refused at exactly one site,
`h = {n: 1}.freeze`. Its next line is `h[:n] += note(9)` inside a
`rescue FrozenError`, so the program needs (a) `freeze` on a Hash/Array and
(b) an `[]=` site that raises Ruby's FrozenError AFTER the right operand has
been evaluated (`arg:9` prints before `hash raised`). The handoff asked first
which corpus programs freeze a container and which of their stores are in
view.

## Measurement 1 — who freezes a container, and what else do they refuse?

For every `test/*.rb` that mentions `.freeze`, emit with
`SPINEL_CRYSTAL_WHYS=1`. Programs whose ONLY refusal is the container freeze
(from 360 files mentioning `freeze`):

  frozen_hash_opassign_guard        compound `[]=` on a frozen Hash
  frozen_mutation_arg_eval_order    the target
  hash_dup_recursive_poly_param     clone + `frozen?`
  hash_poly_key_tag_check           read-only frozen Hash, poly keys
  issue_3001                        delete/clear/merge!/replace
  map_bang_fresh_receiver           map! then freeze
  merge_boxed_source_block_through_param
  one_string_or_handle_arm          read-only frozen Hash
  typed_hash_value_boxed_arg        read-only frozen Hash
  (+ const_alias_of_nil_int_element, const_nil_int_element_past_4096_scopes,
   empty_hash_const_value, isa_fold_leading_statements, and
   compact_path_builtin_parent_const_reads from the full manifest delta)

All 63 programs that freeze a `{...}.freeze` hash are REFUSED at HEAD.

## Measurement 2 — hand-patched emission

`/tmp/exp/freeze/p.cr` (the emitted prelude + a hand-written tail):

```crystal
module SpFrz ... end                      # existing runtime module
h = SpFrz.freeze({ :n => 1_i64 })
begin
  SpFrz.aset(h, :n, h[:n] + note(9_i64))
rescue FrozenError
  puts("hash raised")
end
p(h)
```

prints `arg:9` / `hash raised` / `{n: 1}`, byte-identical to CRuby — so the
shape works and the ordering is expressible. The final implementation uses
`.tap { SpFrz.check(h) }` on the right operand instead of a helper, which
keeps the operator spelling and the value semantics.

## Gate chosen (sound by construction)

A container `freeze` is claimed only when the WHOLE program can mutate a
container only through the sites the emitter checks:

* any `frozen?` read anywhere -> keep the refusal (a clone's bit is untracked,
  and `hash_dup_recursive_poly_param` would DIFF on it);
* any plain `[]=` call (including a slice store) -> keep the refusal;
* any container mutator (`push`/`<<`/`concat`/`merge!`/`clear`/`delete`/...)
  -> keep the refusal (`issue_3001`, `merge_boxed_source_block_through_param`,
  `map_bang_fresh_receiver`);
* a single-index COMPOUND store (`h[k] += v`) is checked: the emitted form is
  `recv[k] = (recv[k] op value).tap { SpFrz.check(recv) }`, so the check runs
  after the value, as Ruby's `Hash#[]=` does. Only a plain local/ivar receiver
  is claimed (the receiver is read more than once).

Where no container mutation exists at all, `freeze` is a pure no-op and is
emitted as `SpFrz.freeze(recv)`.

## Result

Manifest delta is EXACTLY ten programs. All ten were REFUSED; run through
`scripts/crystal_corpus.sh`: 8 PASS, 1 DIFF, 1 BUILDFAIL.

  PASS       const_alias_of_nil_int_element
  PASS       const_nil_int_element_past_4096_scopes
  PASS       empty_hash_const_value
  PASS       frozen_hash_opassign_guard
  PASS       frozen_mutation_arg_eval_order   (the target)
  PASS       isa_fold_leading_statements
  PASS       one_string_or_handle_arm
  PASS       typed_hash_value_boxed_arg
  BUILDFAIL  compact_path_builtin_parent_const_reads
             (unrelated: `Regexp::Syntax::Token::Syntax__Token__All` is not
              the name the nested class declares)
  DIFF       hash_poly_key_tag_check
             (`fetch_it(2)` on a `Hash(String, String)` raises Crystal's
              `KeyError`; Ruby's `Hash#[]` answers nil. A latent divergence
              the freeze refusal had been masking; the fix needs the
              boxed-key hash read model.)

0 PASS regressions. Gate green (build, refusal gate, manifest 2,164 emitted /
9,159, inventory 32 rows, ledger agree=117 refuse=17 diverge=0).

Counts at HEAD: PASS 2,019 / DIFF 33 / EXITDIFF 2 / BUILDFAIL 110 /
REFUSED 6,995. One inventory row is owed at the next adoption
(`test_hash_poly_key_tag_check`, family `hash-key-kind`, structural).
