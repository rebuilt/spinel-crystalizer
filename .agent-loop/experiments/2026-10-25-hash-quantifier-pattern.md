# 2026-10-25 — Hash quantifiers with a pattern argument

- Date: 2026-10-25 (iteration 9)
- Corpus key / file: `test_hash_all_pattern` (DIFF, fixable)
- Hypothesis: Ruby's `Hash#all?`/`any?`/`none?`/`one?` with a pattern compares
  the pattern with each `[key, value]` **pair Array** (`pattern === [k, v]`).
  Crystal's Hash yields a `{k, v}` Tuple, so the emitted native
  `.all?([:a, 1])` compares an Array pattern with a Tuple and answers false
  wherever Ruby answers true.
- Cheapest discriminating test: emit/build/diff the target, and a standalone
  Crystal probe of the block forms.

## Standalone evidence

```crystal
h = { :a => 1_i64, :b => 2_i64 }
h.all?([:a, 1_i64])                                  # false  (Tuple vs Array)
h.all? { |kv| [:a, 1_i64] === kv.to_a }              # correct
h.any? { |kv| [:b, 2_i64] === kv.to_a }              # true
h.none? { |kv| [:c, 3_i64] === kv.to_a }             # true
h.one? { |kv| [:a, 1_i64] === kv.to_a }              # true
```

Note the block takes ONE parameter: Crypto's `Hash` quantifiers yield the
`{k, v}` Tuple as a single value, so `|k, v|` binds `k` to the tuple and `v` to
nil. `kv.to_a` is Ruby's pair Array. `===` (not `==`) keeps Regexp / Range /
Class patterns working when they can apply.

## Change

In `cr_emit_call_special`: when the receiver is a Hash, the call is one of the
four quantifiers, there is exactly one argument and no block (and no user method
of that name), emit

```crystal
(__sp_hqN_p = <pattern>
 <recv>.all? { |__sp_hqN_kv| __sp_hqN_p === __sp_hqN_kv.to_a })
```

The pattern is hoisted so it is evaluated once, as Ruby does (the receiver is
still evaluated once, before it).

## Result

- Target: DIFF → **PASS** (all seven lines, including the empty/one-element
  corners and the integer-keyed hash).
- Emission manifest changed for exactly two programs: the target and
  `test_count_uses_equality`. The latter exercises `h.any?(Array)` etc.; it is
  a baselined DIFF and stays DIFF (re-run: DIFF), so no PASS moves.
- 2-file subset: 1 PASS, 1 DIFF (unchanged).

## Conclusion: keep

The rewrite is one emitter arm, needs no runtime helper, and matches Ruby's
pair semantics exactly. It also fixes the Class-pattern shape (`any?(Array)`)
in principle, but `test_count_uses_equality` still diverges on its
`count(item)` lines, which are a separate `==`-vs-`===` item.

## Follow-up

`test_count_uses_equality` remains structural (`count` uses `==`, quantifiers
use `===`); its quantifier lines now take the corrected path but the program's
first divergence is `count`.
