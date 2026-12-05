# n265 — `Integer#to_i` is Ruby's identity (and `nil.to_i` is 0)

## Hypothesis

`test_int_min_plain_locals` emits `p x.to_i` on a local whose static type is a
definite `Int64`. Ruby's `Integer#to_i` answers the receiver, while Crystal's
`Int#to_i` converts to **Int32** and raises `Arithmetic overflow
(OverflowError)` once the value is outside that range — so the program's
`-2**63` operand crashed. Emitting the receiver itself (no conversion) is
Ruby's answer.

## Probe (Crystal 1.19.1)

```sh
bin/spinel --target crystal test/int_min_plain_locals.rb -S > prog.cr
grep -n 'to_i' prog.cr     # p(x__bp27.to_i())
crystal build --release -o prog.bin prog.cr && ./prog.bin
# Unhandled exception: Arithmetic overflow (OverflowError)
```

Hand-patching the one line to `p(x__bp27)` builds and prints byte-identically to
CRuby, so the whole program is that one arm.

## Change

An arm in the main call emitter, beside the existing `TY_FLOAT#to_i` arm
(which already routes to `.to_i64`):

- a definite `TY_INT`/`TY_BIGINT` receiver with no block and no arguments emits
  the receiver itself (`cr_emit_recv`);
- a **nilable** `TY_INT` receiver (`cr_recv_is_nilable` or
  `cr_arg_read_may_nil`; the Crystal backend spells those as a real
  `Int64 | Nil`) emits `(recv || 0_i64)`, because Ruby's `nil.to_i` is `0`;
- a nilable `TY_BIGINT` keeps the old path (its union has no `0` spelling
  here);
- a program-defined `to_i` (`cr_user_method_ok`) and a reopened builtin
  (`cr_reopened_builtin_method`) keep their own dispatch.

## Measured

- Emission manifest delta is exactly 4 programs: `test_int_min_plain_locals`,
  `test_integer_conversion_of_nilable` (the nilable arm),
  `test_bundle_string_c` and `test_if_isa_fold_oint_arm` (ordinary `to_i`
  users).
- All 202 corpus programs that mention `.to_i` (plus those four) re-run through
  `scripts/crystal_corpus.sh` (8 jobs): 53 PASS / 3 BUILDFAIL / 2 DIFF / 144
  REFUSED, and exactly two transitions against the adopted baseline:
  - `test_int_min_plain_locals` **DIFF -> PASS** byte-identically (the gain);
  - `test_integer_conversion_of_nilable` **BUILDFAIL -> DIFF**: the nilable
    `to_i` fix lands, and the program then crashes on its next seam — Ruby's
    `[4][ARGV.size + 1]` is `nil` while the emitter's literal-array read is
    Crystal's raising `[]` (the parked nil-extension read model). One
    inventory row is therefore OWED at the next adoption (family
    `nil-extension`, `structural`); the two stale `fixable` rows
    (`test_int_min_plain_locals`, `test_reduce_no_init_hash_merge`) drop there
    too. No new row is added now because the gate validates the inventory
    against the still-old baseline.
- `test_bundle_string_c` and `test_if_isa_fold_oint_arm` hold their baselined
  PASS.
