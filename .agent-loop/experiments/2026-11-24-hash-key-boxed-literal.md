# 2026-11-24 — `Hash#key?` on a boxed-key hash: 1 PASS, and the 8-program trap (phase n70)

Item: `## NEXT` named `Hash#key?` on a boxed value (10 sole-obstacle programs,
one refusal site, `src/codegen_crystal.c:34180`).

## Measured frontier

16 corpus programs mention the refusal; 10 report it as their ONLY obstacle
(`unsupported=1`) in the 20261123-135349 emission logs:
`test_empty_hash_param_default`, `test_hash_empty_literal_alias_key`,
`test_hash_nil_key_caller_local`, `test_hash_nil_key_method_answer_begin`,
`test_hash_nil_key_method_answer_case`, `test_hash_nil_key_method_answer_elsif_ladder`,
`test_hash_nil_key_method_answer_logic`, `test_hash_nil_key_method_answer_logic_bare`,
`test_hash_nil_key_method_answer_rescue_mod`, `test_hash_nil_key_method_answer_rescue_mod_bare`.

## Experiment 1 — is the refusal just a stale name-map gap? MOSTLY NO

`cr_call_renames` already maps `key?` -> `has_key?`; the refusal is a guard that
jumps in front of that rename. Disabling the guard (a one-token `if (0 && …)`
patch, reverted) and running all 16 programs through emit + `crystal build
--release` + diff against `.expected`:

    1 PASS   test_hash_empty_literal_alias_key
    8 DIFF   every *_key_method_answer_* variant
    2 BUILDFAIL
    5 REFUSED (a second obstacle: unsupported=2..23)

The 8 DIFFs are NOT this arm's fault: each of those programs is

    ints = [5, 6]
    [ARGV.size + 7, ARGV.size].each { |i| b = ints[i]; p first_seen([3, b, 3, b], i) }

and `ints[7]` answers nil in Ruby while the emitted `ints[i]` raises Crystal's
`IndexError` — the parked dynamic out-of-range index read (the nil-extension
family, iterations 503/528/592/604). So the honest ledger for the ungated arm is
**1 PASS for 8 programs that crash where CRuby answers**, which the loop rejects
(iteration 503's precedent). The `key?` answer is never even reached there.

## Experiment 2 — the rename's ANSWER is right, except for Float keys

Probe through the real emitted prelude, boxed-key hash, POLY parameter key:

    def f(k); h = {}; h[k] = 1; p h.key?(k); p h.key?("no"); p h.include?(k); …
    f(3); f("s"); f(nil); f(:a)

byte-identical to CRuby: the pinned boxed hash emits as a real Crystal
`Hash(SpValue, SpValue)` and its `has_key?` compares through SpValue's
Ruby-faithful `==`/`hash`, so `has_key?(raw_key)` finds the `sp_box(key)` the
store put in.

Literal keys, same probe: identical for Symbol, String, Integer, nil and true —
**except** `g = {1 => "a"}; g.key?(1.0)`, where CRuby says `false` and the boxed
carrier says `true`. Cause: Ruby's Hash compares keys with `eql?`
(`1.eql?(1.0)` is false) while the carrier's key protocol is `==`.

## Experiment 3 — that `eql?` difference is PRE-EXISTING, in the store path

    def mk; h = {}; h[1] = "a"; h[1.0] = "b"; p h, h.size; end
    CRuby   {1 => "a", 1.0 => "b"}   2
    Spinel  {1 => "b"}               1

i.e. the boxed-key `[]=` already merges Integer and Float keys (and `h[1.0]`
already answers `"b"` where Ruby answers `"a"` for a hash that stored both).
This turn does not touch that: it is the boxed container's key protocol, not the
`key?` arm, and changing `SpValue#hash`/`==` to `eql?` semantics would move every
boxed-hash lookup in the corpus. Recorded for a future rung.

## Landed

The arm is narrowed, not removed: the refusal keeps firing unless

  * `cr_recv_pin_kind(g, recv) == 2` — the receiver really is a hash the emitter
    pinned to the boxed KEY kind, so it emits as a Crystal `Hash(SpValue, V)`
    rather than an `SpValue` (the distinction the guard was blurring), AND
  * the key is a `cr_node_is_literal` scalar, AND
  * that literal is not a Float (Experiment 2's `eql?` case).

Measured: 1 REFUSED->PASS (`test_hash_empty_literal_alias_key`, byte-identical),
the other 15 programs keep their named refusal, and the emission manifest delta
is exactly that one program (9,159 programs, 2,336 emitted / 6,823 refused).

## Next step for this family

* The 8 `*_key_method_answer_*` programs want the dynamic out-of-range index
  read (`ints[ARGV.size + 7]` -> Ruby's nil) — that rung, not this one, is their
  blocker; it is the parked nil-flow/nil-extension model.
* The variable-key `key?` shape joins them there: it is already translatable
  (Experiment 2), and its corpus programs will land with that read.
* `SpValue`'s boxed-hash key protocol wants Ruby's `eql?` (Float/Integer merge,
  and `true`/`1`); full-corpus rerun required.
