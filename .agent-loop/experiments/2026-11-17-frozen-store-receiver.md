# frozen-container store + `FrozenError#receiver` (item n3c)

Target: `test/issue_3119.rb`. CRuby 4.0.9 answers `{a: 1}` / `true` / `true`.

## Measurement (before any source change)

`SPINEL_CRYSTAL_WHYS=1 bin/spinel --target crystal test/issue_3119.rb -S`
reported exactly two whys, both
`method 'freeze' is not available on this receiver (Crystal has no freeze; a
Hash is not frozen at runtime)`.

The cheapest discriminator was a hand-patched emitted program: take the same
program with `\.freeze` stripped (which emits `unsupported=0`), then manually

1. freeze each receiver (`h = SpFrz.freeze({:a => 1})`, `h2 = ...`,
   `s = SpFrz.freeze(S.new(1))`),
2. wrap the store in `(SpFrz.check(h); sp_hash_store_any(h, :b, 2))` and the
   `delete` the same way,
3. give `class FrozenError` a stored receiver slot and set it in
   `SpFrz.check`.

Two findings:

- a property typed `Reference?` or `Object?` does not compile ("can't use
  Reference in unions yet"), so the recorded object must be boxed. `sp_box(o)`
  is emitted only for classes that need it; `SpValue.new(SpBox.new(o))` inside
  the generic `forall T` compiles for every frozen receiver kind (Hash, Array,
  String, user class), measured.
- `e.receiver.equal?(x)` then answered **false**: `sp_ident` sees through a
  `SpValue` but not through the `SpBox` the value carries. A gated
  `sp_ident(a : SpValue, b)` overload that unwraps `SpBox` made both identity
  answers `true`; the comparison itself is unchanged for every other program
  because the overload is emitted only when the program reads `.receiver`.

Patched program output then matched CRuby byte-for-byte: `{a: 1}` / `true` /
`true`.

## Implementation

- `cr_frz_hash_store` (scan + emitter, one predicate): a plain `h[k] = v` on a
  concrete Hash with a re-readable receiver and effect-free operands is a store
  the emitter can wrap in `SpFrz.check`; `cr_scan_container_freeze` no longer
  vetoes every `[]=`.
- `SpFrz.check` now raises through one `SpFrz.raise_frz(o, msg)` that records
  the receiver; every other frozen raise site (the statically frozen Array
  raise, the two frozen-String raises, `sp_str_shovel_frz`, the boxed
  ivar-reflection helpers, the generated writers) goes through the same helper
  or `SpFrz.check`, and `FrozenError#receiver` answers it (Ruby's
  `ArgumentError: no receiver is available` when nobody recorded one).
- The scan builds its own parent map and ignores nodes a desugar has left
  unrooted: the analyzer's block lowering leaves a synthesized
  `__enum_acc << …` that used to veto a container freeze nothing can reach.
  A container `freeze` inside a `Struct.new`/`Data.define` block is NOT claimed,
  because its constant scoping is a measured CRuby divergence
  (`test_struct_block_constant_init` would emit `Line::FLAGS` where CRuby raises
  `NameError`).

## Result

Manifest delta 46 programs (all `freeze`-bearing), exactly one status change:
`test_issue_3119` REFUSED -> **PASS**, byte-identical to CRuby. The 46 re-ran
through `scripts/crystal_corpus.sh`: 43 PASS / 3 BUILDFAIL, 0 DIFF, 0 PASS
regressions. Gate green.
