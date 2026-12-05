# The default-block Hash's String value slot (n269)

Item: `test/hash_default_block_string_mutated.rb` (BUILDFAIL). The handoff sized
two pieces (widen the value slot to `String | SpStr`; route the read's
`<<`/`concat` through the shared-handle shovel). Hand-patching the WHOLE program
first found three further seams the two pieces expose, all in the same program:

1. **the block's plain-String store** (`hh[k] = k.to_s * 2`, `hh[k] = "#{k}-"`):
   widening the slot does not make the hash hold a MUTABLE String. Ruby's `<<`
   through a later read mutates the STORED String, so `p kh` prints
   `{ab: "abab!"}`; a plain Crystal String store answered `{ab: "abab"}`. The
   block's store value must be `SpStr.wrap(...)` when the block parameter's hash
   slot was widened.
2. **`Hash.new(+"d")`** (`dv[:q] << "!"`): the default VALUE object is shared by
   every missing key, so the append must mutate the boxed default in place
   (`sp_shovel_boxed(dv[:q], sp_box("!"))`); the read is an `SpValue`, and the
   existing boxed-shovel arm only claimed a pin-kind-2 local.
3. **a boxed `Hash.new { }` local or IVAR** (`ah`, `Log#@by`): the block STORES
   its answer, but the emitted read was `[]?` (Crystal's `[]?` bypasses the
   default block and answers nil), so the store was invisible. The read must be
   `[]`.

## Commands and result

- `bin/spinel --target crystal test/hash_default_block_string_mutated.rb -S`
- hand patch of the emitted `.cr`: V widened to `String | SpStr`, kh/ih stores
  wrapped, reads `sp_str_shovel`/`sp_mut_upcase`, `dv` through
  `sp_shovel_boxed`, `ah`/`@by` reads `[]`.
- `crystal build --release` then `diff` against CRuby: **byte-identical** (the
  SpStr-only slot variant also built and agreed; the union was chosen because a
  plain-String DIRECT store into the hash stays legal).

## Landed

The union-spelling implementation: `dflt_spstr_hashes`/`dflt_spstr_params`
declaration records, `cr_emit_dflt_spstr_store_val` for the block store,
`cr_read_is_dflt_spstr` on the shovel/bang arms, `cr_local_dflt_box_hash` on the
boxed shovel, and `cr_recv_block_dflt_hash` (local single-write block form and
an ivar-chain write scan) suppressing `nilmiss`/`nilable` on the index read.

Manifest delta: exactly 3 programs (`test_hash_default_block_string_mutated`
BUILDFAIL->PASS, `test_hash_default_proc` and
`test_hash_new_default_block_assign` PASS held). The 153 programs that mention
`Hash.new` were re-run: 33 PASS / 4 BUILDFAIL / 116 REFUSED, the target the only
transition, 0 PASS regressions, 0 new DIFF. Gate green (agree=177).
