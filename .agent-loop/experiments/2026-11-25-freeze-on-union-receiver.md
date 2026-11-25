# 2026-11-25 — iteration 71: `freeze`/`frozen?` on a POLY/union receiver (driver Item C)

Hypothesis (from the handoff): n96 built the `SpFrz` registry and the write-site
checks; the family is missing only the per-kind dispatch AT THE CALL, "in the
shape of iteration 787's `sp_count0`". If so, one gated `sp_freeze_any` /
`sp_frozen_any` pair plus narrower `cr_missing_method` rows claims the 15
sole-obstacle programs that name the two methods.

## Census (HEAD `14b3ba59b`, all baselined REFUSED)

17 programs still refuse on a `freeze`/`frozen?` line (emissions and `.err`
refusals in `/tmp/exp/inc71/`, the site digest from `/tmp/exp/inc71/sites.sh`):

| program | site | receiver shape |
| --- | --- | --- |
| test_array_concat_shared_operands | :40 `a = [1, 2].freeze` | array literal, later `a.concat` inside `rescue` |
| test_obj_array_self_ref_walk | :71 `f.freeze` | array literal, later `f.pop`/`f.shift` inside `rescue` |
| test_cached_store_nilable_value | :49 `put_at([1, 2].freeze, …)` | container literal as an ARGUMENT |
| test_each_with_index_map_interp_handle | :3 `STAGES = %w[…].freeze` | constant container |
| test_hash_dup_recursive_poly_param | :50 `p cl(f).frozen?` | frozen hash read back through a method hop |
| test_merge_boxed_source_block_through_param | :107 `frozen_into(…, […][0])` | frozen hash + mixed-literal element |
| test_rbs_hash_return_box | :13 (next line is a `frozen?`) | boxed hash key read |
| test_share_poly_passthrough_literal | :9 `def keep(t) = (t << "!" unless t.frozen?; t)` | POLY parameter, mutated by `<<` |
| test_dispatch_raise_arms_fallback_param | :15 `type << "!" if type.frozen? == false` | POLY parameter, mutated by `<<` |
| test_spliced_tail_case_published_call | :56 `machines[3].typed[1].frozen?` | boxed (SpValue) element read |
| test_class_value_own_name_dispatch | :30 `p n, n.frozen?` (`n = k.name`) | class-value union → `Class#name` |
| test_boxed_matchdata_string | :5 `p m.string.frozen?` | `MatchData#string` (TY_STRING) |
| test_struct_block_constant_init | :8 (a `freeze` in the Struct block) | class-body constant |
| test_issue_2953 | `C001.frozen?` | class value (parked class-value model) |
| test_issue_3038 / test_issue_3131 | IO#read into a frozen outbuf | needs FrozenError from the IO leg |
| test_toplevel_self_main | — | now emits (n80's `SpMain` arm), no longer in the family |

## Probe 1 — the dispatch is NOT missing where the receiver narrows

`/tmp/exp/inc71/p1.rb`:

    a = [+"s", 1][0]
    p a.frozen?
    b = [1, 2][0]
    b.freeze
    p b.frozen?, b

Emits at HEAD and is byte-identical to CRuby (`false`, `true`, `1`). The mixed
literal's String arm is a mutable `SpStr` (answers both names through
`cr_spstr_mutator`), the Integer arm is an immediate (n684's no-op `freeze`, and
`frozen?` rides the same arm). So a union read whose arms are already concrete
needs nothing.

## Probe 2 — the container literal is the uncovered shape

`/tmp/exp/inc71/p2.rb`: `a = [1, 2].freeze; p a.frozen?` → refuses with
`method 'freeze' is not available on this receiver (Crystal's Object has no such
method)`: n96's container arm (`cr_missing_method`'s caller at
src/codegen_crystal.c:34189) is gated on `g->uses_container_freeze`.

## Why that gate is the blocker, not the missing arm

`cr_scan_container_freeze` (src/codegen_crystal.c:8965) sets `uses_container_freeze`
only when the program has a container `freeze` AND no `unchecked` mutation, where
`unchecked` is set by

* **any `frozen?` read anywhere** (":8994 — a cloned container's bit is not
  tracked here, so the answer could be wrong for the frozen one"), and
* any container mutator that is not the compound store or an already
  frozen-checked mutator (`cr_frz_index_store`, `cr_frz_hash_mutator`,
  `cr_frz_static_array_mutator`, `cr_frz_checked_mutator`).

The two conditions are exactly what these programs need. Ten of the fifteen
freeze a container and then mutate it, or read the bit back through a hop:

* `a.concat([ConcatPair.new(3), 0].first)` / `f.pop` / `f.shift` inside
  `begin … rescue => e; p e.class` — CRuby answers `FrozenError`, and the answer
  the program prints IS the frozen-bit enforcement at a mutator, which today
  exists only for the compound store;
* `cl(f).frozen?` and `frozen_into(…, {…})` need the bit to survive a method hop
  and a `clone`, which the scan's own comment names as untracked.

Emitting `SpFrz.freeze(x)` for those calls without the mutator-side check would
make the mutation succeed, so the `rescue` body runs and the program prints its
own value where CRuby prints `FrozenError`. Every one of those programs is
REFUSED today, so the cost is not a PASS regression but **a new DIFF per
program** — ten new inventory rows for ten programs that still do not pass. That
is the trade the loop's non-negotiable rule ("a hidden divergence is not
progress") refuses.

Three residual shapes are separate parked models, confirmed by their site:
`frozen?` on a CLASS VALUE (test_issue_2953, test_class_value_own_name_dispatch
— the parked class-value model), `frozen?` on `MatchData#string`/`#source`
(Ruby's answer is the RECEIVER's bit, `false` without
`--enable-frozen-string-literal`, while `Class#name` is frozen — so no static
default for a computed String is correct), and `frozen?` on a boxed SpValue read
(test_spliced_tail_case_published_call — the parked boxed-container /
union-member dispatch).

## Conclusion / cheapest unblock

No source change lands this turn. The rung the family needs is the mutator side,
not the call side:

1. emit a frozen-bit check for the ~20 names in `cr_container_mutator_name`
   (plus `cr_spstr_mutator`) at the call site when `g->uses_frozen_model` is set
   — one gated `sp_frz_check(x)` raising the n96 `FrozenError` with Ruby's
   `can't modify frozen <Class>: <inspect>` text, receiver evaluated once;
2. carry the bit through the method hop the scan refuses today (a by-value
   `SpValue`/`Reference` argument reads the same registry, so the only real gap
   is `clone`/`dup`: Ruby's copy is never frozen);
3. then claim `freeze`/`frozen?` for POLY / emitted-union / boxed-slot receivers
   through `sp_freeze_any` / `sp_frozen_any` (immediates answer self/true, the
   rest through `SpFrz`), dropping the `frozen?` veto in
   `cr_scan_container_freeze`.

Step 1 is the item; steps 2-3 are its follow-ups. The per-kind dispatch alone is
corpus-negative and was not landed.
