# Fifth upstream sync: one-string fallout

Date: 2026-10-31
Base before: `c9bfcfd1d` (crystal/agent-loop, pre-merge)
Upstream: `upstream/master` `00abb4825` (3,077 commits from `78f436e06`)
Merge commit: `7421af952`

## Hypothesis

The merge itself would be small (the Crystal emitter is a separate source
file), but the analyzer's one-string rewrite (`34bc89d2b` "Every String slot
holds the handle", `a2eb878c1` "Delete the String promote passes") would remove
the per-node `TY_STRBUF` promotions the emitter used as its mutable-String
signal, and the new method-version/main-singleton tables would change the name
a call sees. Both would show up as PASS regressions the corpus gate names.

## Commands

```sh
git merge upstream/master                     # 3 conflicts
make -j"$(nproc)" bin/spinel                  # link error: share_check.o
bash scripts/crystal_corpus_list.sh > /tmp/opencode/corpus-merge-list.txt
bash scripts/crystal_corpus.sh ... /tmp/opencode/corpus-merge 8
bash scripts/crystal_corpus_gate.sh /tmp/opencode/corpus-merge/results.txt
```

## Results

Conflicts: `Makefile`, `docs/README.md`, `src/main.c` only. Union resolution;
upstream deleted `src/share_check.c`, so its object is removed from
`SPINEL_OBJ`. `codegen_crystal.o` and the `$(wildcard src/*.h)` dependency stay.
Also fixed a latent `g->parent`-as-int use in the `each_cons` block path (it
is the parent map; the call id is `g->parent[block]`).

First full run: **PASS 1,293 / DIFF 102 / BUILDFAIL 365 / REFUSED 7,397** over
9,159 programs, **16 PASS regressions** (9→REFUSED, 5→BUILDFAIL, 2→DIFF).

## Regressions and their fix

- **Mutable-String reads (9).** `cr_value_reads_spstr` now recognises an
  element read out of a tracked container (`[]`, `first`, `last`, `fetch`,
  `dig`, `sample`, `min`, `max`, and the count forms' arrays);
  `cr_value_mut_container` recognises `String.new`, `values`, and the count
  forms; `prepend` and `Array#sample` (on a tracked container) are allowed.
- **Array widening (1).** `TY_STRING` and `TY_STRBUF` compare equal as element
  kinds in `cr_find_pushed_elem`/`cr_literal_store_widens`, so a homogeneous
  SpStr array is not boxed to `Array(SpValue)`.
- **map!/collect! (2).** They use their own typed fold that already unboxes the
  element; `cr_emit_block` no longer unboxes a second time.
- **concat literal (1).** A literal the inference typed `poly_array` still
  derives its scalar element kind from its elements, so `[2].concat([1, nil])`
  widens to `([2] of Int64?)`.
- **Empty-array argument (1).** `cr_scan_pin_flow` pins a caller's empty array
  to `Array(SpValue)` when the callee parameter the analyzer widened is
  `TY_POLY_ARRAY`.
- **`+=` on a handle (1).** The `LocalVariableOperatorWriteNode` arm accepted
  only `cr_local_type == TY_STRING`; a handle-typed local is `TY_STRBUF` and
  now also routes a non-String operand through `sp_str_plus`.
- **Nil hole in a pinned array (1).** A block that TESTS its parameter for
  nil/truthiness (`b ? b.n : nil`) unboxes through the new `sp_unbox_as?`;
  the gap scan also accepts empty literals.
- **Main's singleton method (1).** `mc_number_versions` is now called from
  `codegen_program_crystal`, and `cr_scope_name` spells `Scope.main_n` as
  `k__main<n>` at the def and `cr_translate_name` routes main-context calls to
  it; every other context keeps Object's plain `k`.
- **Global Hash of mutable Strings (1).** `cr_scan_globals` records a global
  Hash that stores an SpStr as a poly-value hash, and `poly_store` treats the
  slot as one, so the store boxes the value and the `<<` read dispatches.

## Adopted run

`20261031-174500` (9,159 programs): **PASS 1,314 / DIFF 105 / EXITDIFF 2 /
BUILDFAIL 363 / BUILDTIMEOUT 0 / REFUSED 7,375**. Corpus gate against the
pre-merge 1,265 baseline: **PASS, 0 regressions**. That is +46 over the 1,268
expected at the pre-merge HEAD (iterations 396/399 were never adopted into the
baseline); 1,220 new upstream programs contribute 39 PASS / 33 DIFF /
76 BUILDFAIL / 1,072 REFUSED. Inventory 105/105 (40 added, 1 stale removed);
ledger agree=107 refuse=19 diverge=2; agent gate green.
