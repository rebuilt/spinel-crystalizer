# 2026-10-28 — two of the four new seams: SpStr reads and widened-hash `dig`/`values_at`

## The four seams

The full run's BUILDFAIL count rose 317 → 321; diffing the two runs' BUILDFAIL
sets names exactly four programs, each one seam past a recently-translated name:

| program | first error |
|---|---|
| `test_receiver_before_arguments` | `undefined method 'includes?' for SpStr` |
| `test_int_hash_nil_key_lookup` | `expected argument #1 to 'Hash(SpValue, SpValue)#dig' to be SpValue, not Nil` |
| `test_empty_hash_param_default` | `sp_send_any` given a union (the parked parameter widening) |
| `test_hash_reader_as_key` | `@hash` must be Int64, not Nil (the parked nilable-ivar rung) |

Two were turn-sized; two belong to representation rungs already parked.

## Landed

**1. Read-only String methods on the mutable wrapper.** `SpStr` carries only the
mutators, so `String.new("abc").include?("b")` emitted `includes?` on the SpStr
and failed. `include?`, `index` and `rindex` now emit `(recv).to_s` and the
string method on the backing String (the receiver is still evaluated once).
`test_receiver_before_arguments` **PASSes**.

**2. `Hash#dig`/`#values_at` on a widened hash.** The emitted
`Hash(SpValue, SpValue)` needs boxed keys; `g.dig(nil)` passed a bare nil. Both
names now box every key when the receiver is the pinned boxed hash
(`cr_recv_pin_kind == 2`), mirroring what the index read already does. The same
program then hit `h.values_at(nil)` on a *concrete* `Hash(Int64, Int64)`, where
Ruby answers nil for the missing entry and Crystal rejects the key: that shape is
now **refused by name**, so `test_int_hash_nil_key_lookup` is REFUSED rather than
BUILDFAIL (M3 progress, no PASS).

## Measured

- `test_receiver_before_arguments`: BUILDFAIL → **PASS**;
- `test_int_hash_nil_key_lookup`: BUILDFAIL → **REFUSED**;
- 41 baselined-PASS programs that call `.dig(`/`.values_at(`/`.include?(`/
  `.index(`/`.rindex(` were re-run: **all 41 PASS**;
- manifest diff: exactly the two programs above.

Expected adopted-relative counts: **PASS 1,040**, DIFF 71, BUILDFAIL 319,
REFUSED 6,509.
