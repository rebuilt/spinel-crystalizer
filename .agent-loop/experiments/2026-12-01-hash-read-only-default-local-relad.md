# n175 (iteration 32) — re-land the read-only `Hash.new(default)` local

Item: `test/hash_fetch_block_int_min`, whose only refusal is line 30
`e = Hash.new(m)` → "Hash.new(default) in value position". n173 built and
reverted this rung because the emitted program then crashed on the mixed-width
integer arithmetic (`k.size + m`); n174 fixed that family, so the rung is
re-applied here.

## Pieces (as spelled in `2026-12-01-hash-new-default-read-only-local-n173.md`)

1. `cr_reads_default_proc(CrGen*)`, factored out of `cr_hash_dflt_claim`.
2. `cr_local_index_stored(CrGen*, const char *name)`.
3. A declaration-wedge branch before the ordinary one: when
   `!wedge_ok && hdefarg >= 0 && hblock < 0 && lt == TY_POLY` and the local has
   no `name[...] = ...` store and the program reads neither `default_proc` nor
   `to_proc`, name K from `cr_find_hash_read_key` and V from the default's own
   comp type, emitting
   `e : Hash(Int64, Int64) = sp_hash_dflt(Hash(Int64, Int64).new, m)`.
4. A gated `sp_hash_fetch(h : SpDefaultHash(K, V), k : K) : V` overload, appended
   only when a one-argument scalar-key `fetch` was emitted on a local in
   `default_hashes` (the block-form `Hash.new { ... }` wrapper). Set through a
   new `uses_hash_fetch_dflthash` flag and the new `cr_local_block_dflthash`.

## Measurement

- Emit: `unsupported=0` and line 1937 is
  `e : Hash(Int64, Int64) = sp_hash_dflt(Hash(Int64, Int64).new, m)`.
- The prelude gains `def sp_hash_fetch(h : SpDefaultHash(K, V), k : K) : V`
  (line 2118), used by `d.fetch(1)`.
- `crystal build --release` succeeds and the run is **byte-identical** to
  CRuby 4.0.9 (`diff` empty), exit 0 both sides.
- Manifest delta: EXACTLY `test_hash_fetch_block_int_min` (`NEW-EMIT`), so the
  branch and the helper are precisely scoped.
- Targeted 379-program subset (`Hash.new` users ∪ `.fetch` users):
  `test_hash_fetch_block_int_min` REFUSED→PASS and no PASS→anything row. The
  other transitions in the subset are the already-committed n171/n172 gains
  (`test_env_fetch_default_value`, `test_env_as_value`,
  `test_hash_respond_to_to_hash`, `test_hash_new_param_default`,
  `test_hash_new_default_empty`, `test_array_store_empty_container_widens`),
  which the adopted baseline predates.

Residual: `sp_hash_fetch_any` (a key that may be nil or of another kind) still
has no `SpDefaultHash` arm — no corpus program emits one, recorded not fixed.

