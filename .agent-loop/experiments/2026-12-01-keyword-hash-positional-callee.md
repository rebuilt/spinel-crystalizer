# A bare keyword hash as the last positional argument of a call whose callee takes no keywords (n184)

Status: LANDED. +8 PASS, 0 regressions, 0 new DIFF, 0 inventory rows owed.

## Item

Three corpus programs refused ONLY on `a keyword-argument hash in a positional
position` (fresh `SPINEL_CRYSTAL_WHYS=1` at the n183 HEAD `3e22aa0d0`):

| program | site | Ruby's callee |
| --- | --- | --- |
| `test/poly_hash_merge_beside_user_method.rb` | line 8 `item.merge(status: 2)` | `Hash#merge` (the receiver is a hash element); the program also defines `Flash#merge(other)` |
| `test/each_pair_boxed_receiver_key.rb` | line 30 `Store.new.update(z: nil)` | program `Store#update(other)` |
| `test/data_reopen_beside_colliding_const.rb` | line 16 `new(ram:)` | the synthesized `Data.define(:ram)` constructor |

Ruby: when a call passes a bare keyword hash and the callee declares no
keyword parameters, the hash is one more POSITIONAL argument. The emitter's
`NK_KeywordHashNode` expression arm claimed only a Hash receiver's
`merge`/`update`/`merge!` (with `ty_is_hash`), and refused the rest.

## Design (as landed)

`cr_kw_callee_positional_hash` claims the trailing hash as a Hash literal only
when the CALLEE provably takes no keywords:

- some program scope named `name` exists;
- EVERY program scope of that name declares no keyword parameter, no `**kwrest`
  and no `...` forward (`cr_scope_takes_keywords`; a scope with no AST
  parameters answers "takes keywords" and keeps the refusal);
- the receiver is not a definite builtin kind (`1.5.round(half: :even)` and
  `warn(category:)` keep their refusal).

The `round`/`warn` keyword families are therefore untouched: their receiver is
a definite builtin and/or no program scope of the name exists.

## Measured fallout (whole programs, byte-compared to CRuby 4.0.9)

Running the three programs after the keyword-hash arm exposed two further
seams, both closed in the same rung:

1. `data_reopen_beside_colliding_const`'s `new(ram:)` is a RECEIVERLESS
   `new` inside the Data class's own class method, i.e. Ruby's `self.new`. The
   Data constructor is emitted as `def initialize(*, @ram : Int64)` (keyword
   form), so a new arm emits `new(ram: <value>)` for a literal symbol-keyed list
   that names EVERY member exactly once. Probed first by hand: `new(ram: ram)`
   in the emitted file builds and prints CRuby's answer.
2. `poly_hash_merge_beside_user_method` then failed to BUILD at
   `items.replace(items.transform_values { ... })` — the analyzer's lowering of
   `transform_values!`. `sp_hash_replace` required `ty_is_hash(receiver)`, but
   the generic Hash parameter is POLY (Crystal monomorphizes it per call site,
   where the transform's answer type is the receiver's). The new narrow arm
   claims `replace` when the argument is that transform of the SAME receiver
   node, so the helper is exact per instantiation; a value type the block
   actually changes still fails the helper, as an honest build error.

A fourth, smaller piece keeps the new receiverless-constructor shape visible to
the Data member's nil model: `cr_member_arg_may_nil` now counts a receiverless
`new` in this class's own class method as a constructor SITE for the class
(the `new(...)` sites were previously recognised only at a `ConstantReadNode`
receiver). Measured effect: `test_kwarg_value_hoist_ordered` (already PASS)
declares `Pair#first_value` `Int64?` instead of `Int64`, which is Ruby's answer
(nil reaches that member); its output is unchanged.

## Blast radius

`bash scripts/crystal_emission_manifest.sh generate` changed exactly TEN
programs (2,588 → 2,598 emitted / 6,571 → 6,561 refused of 9,159), all REFUSED
at the baseline (so no baselined PASS could regress):

```
test/cmethod_self_call_nullable_boxed      BUILDFAIL (exposure)
test/data_bare_new_in_factory              PASS
test/data_reopen_beside_colliding_const    PASS
test/each_pair_boxed_receiver_key          PASS
test/kwarg_value_hoist_ordered             PASS
test/param_nil_default_narrowed            BUILDFAIL (exposure)
test/poly_hash_merge_beside_user_method    PASS
test_poly_merge_arm                        PASS
test_struct_block_singleton_class          PASS
test_struct_member_from_poly_send          PASS
```

Two exposures, both at their own next seam and both unchanged in kind from
their prior REFUSED verdict:

- `test/cmethod_self_call_nullable_boxed`: the receiverless Data ctor now
  emits, and the program then hits the parked BOXED-nil member read
  (`Setup.new(reu: sp_box(nil))` answers a boxed nil, whose `.nil?` is false,
  where Ruby's member is nil). A fix for the argument-count arm's callee
  resolution (a cmethod of the same leaf resolves as the instance callee) was
  built, measured and REVERTED: it turns this program into a DIFF on exactly
  that boxed-nil member, so the exposure is left as a BUILD error.
- `test/param_nil_default_narrowed`: the constructor's `line` parameter is
  correctly `Int64? = nil`, but the Data member slot stays `Int64` because
  `cr_member_reads_accept_nil` refuses a `.class` read of the member — the
  parked nilable-member model.

## Verification of the three targets

Hand-emitted and `crystal build`-compared to `ruby test/<name>.rb` (CRuby
4.0.9): all three byte-identical.

```
$ diff -u <ref> <got>   # poly_hash_merge_beside_user_method
true
{"a" => {type: 1, status: 2}, "b" => {type: 3, at: "x"}}
{"a" => {type: 1, status: 2, done: true}, "b" => {type: 3}}
```

`each_pair_boxed_receiver_key` prints `{"d" => 4}` (not `{"" => 4}`), and
`data_reopen_beside_colliding_const` prints `S::C64`, `8`, `"c64"`, `2` as
CRuby does.
