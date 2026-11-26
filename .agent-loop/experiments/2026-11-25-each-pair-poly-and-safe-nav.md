# 2026-11-25 (iteration 80): `each_pair` over a receiver whose class is not
# statically known, and safe navigation keeps its nil skip

## The driver's two items are already landed — the run's verdicts are stale

The HANDOFF named `test_hash_default_block_string_mutated` (item A) and
`test_hash_default_proc_key` (item B). Both were landed at HEAD before this
turn: item A as `sp_ix_dflt(h, k)` = `h.has_key?(k) ? h[k] : h.default` at both
index sites (that program is PASS in `20261125-153319`), item B by the
`class Hash(K, V)` reopen's `def default(key : K)` plus the call site boxing the
key. Re-emitting `test_hash_default_proc_key` at HEAD and building it compiles
and runs byte-identical to CRuby — the run's BUILDFAIL row is a cached verdict
from before n105. **A run's status is not a to-do list: re-emit and build at
HEAD before treating a BUILDFAIL as work.**

The same check killed the largest BUILDFAIL cluster the survey named
(`Int64#>` against a union, 4 programs): `test_hash_sort_by_key_rooted`,
`test_issue_2876` build at HEAD (n106's work) and `test_multi_assign_ivar_type`
is a baselined PASS (n107).

## The frontier census after that

`Array#flatten(depth)` (`test_range_overlap_array_flatten_depth`) is refused by
the emitter on purpose (`flatten(depth)` is a no-op on a heterogeneous Crystal
array — n83's measured finding). `test_srange_step_enum_roots` needs a `<`/`>`
on `SpStr` inside Crystal's own `Range#step` (the parked mutable-String
representation). `test_cls_fact_hash_new_default` fails at
`compile-time type is (A | SpValue)` — the parked boxed-dispatch family. All
parked.

The only corpus BUILDFAIL mentioning `each_pair` is `test/safe_nav_iter_stmt`:

    x.try { |__cr_sn14| __cr_sn14.tap { |__cr_sr15| __cr_sr15.each_pair() do |k, v|

`def h(x)`'s parameter is unannotated, so Crystal instantiates it per call site;
the hash site then wants `each`, because Crystal spells Hash's pair iterator
`each` while a Struct's or a user class's own method is `each_pair`. The rename
in `cr_mangle_method_name` refuses when the receiver's class is not statically
known, and here the safe-nav path had already committed to `.each_pair`.

## Experiment 1 — hand-patch proves the shape, and exposes a second bug

`/tmp/opencode/exp/n109c`: replace the call with
`sp_each_pair(__cr_sr15)` and add

    def sp_each_pair(h : Hash(K, V)) forall K, V
      h.each { |k, v| yield k, v }
      h
    end
    def sp_each_pair(x)
      x.each_pair { |k, v| yield k, v }
      x
    end

That builds — and the program then dies with
`undefined method 'times' for nil (NoMethodError)`. So the program has TWO
seams, and the second is a real bug: the poly `times` arm (n635) claims
`x&.times` and emits `sp_times_any(x) { }` OUTSIDE the `try`, whose generic arm
raises where Ruby's `&.` simply skips. A baselined PASS covers the same helpers
only through `x.try { |t| t.times { } }`, so the bug is latent.

## Landing

1. the poly `times` arm is gated `&& !nt_safe_nav(g->nt, id)`: safe navigation
   keeps its `try { |t| t.times { } }` spelling;
2. `cr_each_pair_dispatch()` (the name-keyed test, a plain two-required-parameter
   block, a non-hash static type, and `cr_map_type` answering "not concrete")
   drives a new arm emitting `sp_each_pair(recv) { }` outside the safe-nav path,
   and the safe-nav path's own `try` emits `sp_each_pair(tmp)` inside it, where
   a nil receiver never reaches the call. The helper answers the RECEIVER (Ruby's
   each_pair), so the `tap` self-return wrapper is skipped for it.

## Result

- manifest delta is exactly ONE program (`test_safe_nav_iter_stmt`);
- the target builds and runs **byte-identical to CRuby**;
- a 9-program subset (the target plus the eight baselined PASSes that mention
  `each_pair`) reports **9 PASS** — 0 regressions, 0 new DIFF;
- `bash scripts/crystal_agent_gate.sh` → **GATE: green**
  (agree=132 refuse=17 diverge=0; manifest 2,423 emitted / 9,159; inventory
  clean at 33 rows).
