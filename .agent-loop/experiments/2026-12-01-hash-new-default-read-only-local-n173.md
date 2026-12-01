# n173 (measurement) — the READ-ONLY `Hash.new(default)` local is BLOCKED

Item (from iteration 29's handoff): `test/hash_fetch_block_int_min.rb` refuses
SOLELY on line 30 `e = Hash.new(m)`, where `e` is only READ
(`e.fetch(5, 0)`, `e[5]`, `e.fetch(5) { 0 }`). The analyzer leaves the local
TY_POLY, so the declaration wedge's `wedge_ok` is false and the value-position
`Hash.new(default)` arm refuses the call. The handoff predicted +1 PASS.

## What was built and measured

A separate wedge branch (`hdefarg >= 0 && hblock < 0 && lt == TY_POLY`, no
`e[k] = v` store via the new `cr_local_index_stored`, K from
`cr_find_hash_read_key`, V from the default's own comp type, no
`default_proc`/`to_proc` read in the program) emits
`e : Hash(Int64, Int64) = sp_hash_dflt(Hash(Int64, Int64).new, m)`; the hash
helper `cr_reads_default_proc` was factored out of `cr_hash_dflt_claim` for it.
Manifest delta: EXACTLY ONE program, the target (2,562 emitted vs 2,561) — the
branch is precisely scoped.

Then the emitted program did not build, for a seam the refusal had hidden:

1. line 28 `p d.fetch(1)` where `d = Hash.new { |h,k| ... }` is the runtime's
   `SpDefaultHash`, and `sp_hash_fetch` had overloads for `Hash(K,V)` and
   `Hash(SpValue,SpValue)` only. (Measured independently at the HEAD emission
   of the same program with line 30 rewritten to the block form, so the seam
   predates this rung.) A gated `sp_hash_fetch(h : SpDefaultHash(K,V), k)`
   overload (inner `h.h.fetch(k)` with a block, because Ruby's `fetch` IGNORES
   the default proc and raises KeyError) fixed it; appended only when a
   `cr_local_block_dflthash` fetch was emitted, so the manifest delta stayed
   at one program.

2. The program then BUILT but CRASHED at line 21 `s.fetch("z") { |k| k.size + m }`
   with `Arithmetic overflow (OverflowError)` because **Crystal's mixed Int
   arithmetic takes the RECEIVER's width**: `Int32#+(Int64)` answers Int32 and
   converts the argument with an overflow check. Measured in plain Crystal:

   ```crystal
   x = 1 + 2_i64
   p typeof(x)                 # => Int32   (not Int64)
   p 1_i32 + Int64::MIN        # => Arithmetic overflow
   p Int64::MIN + 1_i32        # => -9223372036854775807  (Int64 receiver: fine)
   ```

   `m` is `-9223372036854775807 - 1` (Int64::MIN) and `k.size` is Int32, so
   Ruby's `-9223372036854775807` becomes a Crystal overflow. Spinel's analyzer
   types BOTH sides TY_INT (emitted Int64), so the emitter has no width fact to
   work from: this is a LATENT-DIVERGENCE family (any `size`/`length`/`index`
   result in arithmetic with a big Int64), not a spelling gap. A fix belongs at
   the arithmetic-operand emission with a width predicate and re-measures on the
   order of the 598 corpus programs that put a size-family call in an arithmetic
   expression (loose grep) — a rung of its own, not this one.

## Conclusion

The read-only default local alone would turn the target REFUSED→**DIFF**
(builds, crashes at run time, stdout mismatch): a hidden divergence. Both source
changes were REVERTED, the tree stayed at HEAD, and the item is parked in
BLOCKERS with the measurement above. The next item taken was the n172 exposure
`test_hash_new_default_empty` (see
`2026-12-01-bare-hash-new-local-reader-n173.md`).

Neighbours stay parked as iteration 29 recorded them (`default_proc` reads, the
boxed-parameter / conditional-alias / boxed-key models).
