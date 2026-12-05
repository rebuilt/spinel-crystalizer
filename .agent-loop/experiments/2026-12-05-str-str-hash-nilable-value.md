# n272 — a String-valued hash slot that receives a maybe-nil value

Target: `test/poly_value_into_str_str_hash.rb` (BUILDFAIL at HEAD).

## Measurement

At HEAD the program emits `@h : Hash(String, String)` for `Bag` (from
`@h = {}` plus `@h["k"] = "v"`) and `b.h["k2"] = c.loc`, where `C#loc` is an
attr_reader over `@loc = nil` (`String?`). Crystal reports

```
expected argument #2 to 'Hash(String, String)#[]=' to be String, not (String | Nil)
```

Hand-patching the emitted file to `@h : Hash(String, String?)` (and the
constructor to `Hash(String, String?).new`) builds and answers CRuby's two lines
(`v`, `/b`) byte-identically. So the whole program is that slot spelling plus
the read side, whose only uses are `puts b.h[...]`.

## Implementation

`cr_ivar_hash_nilval(g, ci, name)` claims a String-valued (concretely mapped)
hash ivar when all of these hold:

- every write `@name = v` in the class chain is the bare empty hash literal
  (so the synthesized constructor takes the same spelling);
- some `[]=`/`store` on the slot stores a value the emitter already treats as
  nilable (`cr_value_may_nil_static`, `cr_arg_may_emit_nil`, `cr_call_may_nil`,
  `cr_call_reads_nilable_ivar`, `cr_recv_nilable_reader`) — the slot receiver is
  the ivar itself or a zero-argument reader of it
  (`cr_hash_slot_recv`/`cr_reader_call_reads_ivar`, resolved on the receiver's
  static class and restricted to the class or a descendant);
- every value-yielding read of the slot tolerates nil (`cr_hash_val_nil_ok`:
  print argument, nil/equality test, if/unless predicate, discarded statement)
  and every other call on the slot is one of the harmless names (`key?`,
  `size`, `delete`, `fetch`, ...); a value/iterator form the widening would
  expose (`values`, `each`) keeps the refusal;
- every reader call for the slot stands only as the receiver of one of those
  checked uses.

`cr_call_reads_nilable_ivar` answers the nilability of the store value without
the emission-order-dependent `nilable_ivars` set: it resolves the reader's ivar
through the class chain and asks `cr_ivar_decl_nilable` directly.

The declaration emits `Hash(K, V?)` (keeping the ivar's own `?`), and
`cr_empty_hash_literal_nilval` gained the ivar arm so the constructor spells
`Hash(K, V?).new` too.

## Result

**1 BUILDFAIL→PASS**, byte-identical to CRuby. The emission manifest delta is
exactly that one program, so no other verdict can move. A 7-program subset
(target plus the n269/n270 default-hash gains, the n271 poly-hash-parameter
target, `test_hash_store_boxed_returns` whose boxed-container chain stays
BUILDFAIL, and the n270 rest-parameter target) is 6 PASS / 1 BUILDFAIL: the
target the only transition, 0 regressions, 0 new DIFF. Gate green (agree=177),
inventory clean.

Counts expected at HEAD: 2,681 PASS / DIFF 38 / EXITDIFF 2 / BUILDFAIL 131 /
REFUSED 6,307 (2,852 emitted of 9,159). The adopted baseline is still 2,672/39;
the two stale `fixable` rows and n265's owed row stay owed to the next adoption.
