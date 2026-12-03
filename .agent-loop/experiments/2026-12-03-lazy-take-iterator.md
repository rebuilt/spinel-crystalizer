# 2026-12-03 — `take` on a blockless iterator chain, the lazy `drop_while`/
# `each_slice` stages, and an ENDLESS Range as a lazy source

## Hypothesis

Three measured leads from iteration 39 (phase n224):

A. `test_int_min_range_iteration` stops on `(m..).each.first`: the analyzer
   lowers bare `first` to `take(1)[0]`, and the `take` arm claims only
   Array/obj-array/Range receivers, so the emitted call is
   `Range::ItemIterator#take`, which Crystal does not define.
   Crystal's `Iterator#first(n)` is a lazy `FirstIterator` (probed), so
   `<recv>.first(n).to_a` is Ruby's Array.
B. `test_lazy_drop_while_each_slice` is refused because `drop_while` and
   `each_slice` are not lazy-consumer stages, and a direct `drop_while` call is
   not renamed to Crystal's `skip_while` (only the `__enum_` passthrough knew
   the mapping).
C. The remaining 19-program lazy family is dominated by ENDLESS ranges
   (`1..`, `1..Float::INFINITY`), which n224 deliberately refused. Crystal can
   walk them lazily as `(1..).each`; `map`/`select`/`reject` are lazy Iterator
   stages and `first(n).to_a` materializes the prefix (probed against CRuby).

## Commands and results

Probes (Crystal 1.19/1.21, both toolchains):

    p (1..).each.first(3).to_a                 # [1, 2, 3]
    p (1..).each.select { |x| x % 3 == 0 }.first(4).to_a  # [3, 6, 9, 12]
    p (1_i64..(1.0 / 0.0)).each.first(3).to_a   # [1, 2, 3]
    p [1,2,3,4].skip(1)                         # [2, 3, 4]
    p (1..10).skip_while { |x| x < 3 }.to_a     # [3..10]
    p (1..10).each_slice(4).first(2).to_a       # [[1,2,3,4],[5,6,7,8]]

Emitter probes: the `lazy` arm (`cr_emit_call_special`, ~56570), the
`take` arms (~47600), `cr_translate_name` (~18597), `cr_lazy_*` (~15000).

## Change

1. `take` on a blockless `each`-family receiver (`cr_recv_lazy_enum_value`) or a
   window/pairing chain (`cr_recv_lazy_window_chain`) emits
   `<recv>.first(n).to_a`; the previous three-name `each_line/each_char/
   each_byte` arm is subsumed.
2. `cr_lazy_consumer` gains `drop_while` (stage, block required) and
   `each_slice`/`each_cons` (stage, blockless only); the chain walk also follows
   the analyzer's `__enum_<name>_<id>(recv, ...)` call, which hands the lazy
   value as ARGUMENT 0, and `cr_translate_name` renames a direct `drop_while`
   to `skip_while` for Array/Range and for a receiver that continues a `lazy`
   chain (`cr_chain_over_lazy`). Pair-shaped stages are claimed only over a
   sequence source (`cr_lazy_source_seq`): a Hash's Crystal skip_while/
   each_slice yield Tuples where Ruby yields pair Arrays.
3. An ENDLESS Range (`1..` or `1..Float::INFINITY`) is a lazy source emitted as
   `<source>.each` when `cr_lazy_endless_chain_ok` proves every consumer
   materializes (Iterator stages only, terminal `to_a`/`entries`/`first`/
   `take`). `cr_recv_endless_lazy` makes the `first`/`first(n)`/`take(n)`
   terminals emit `.first?` / `.first(n).to_a`, since the Array helpers
   (`sp_arr_head`, `sp_first_any`) take an Array.
4. `.each.lazy` looks through the blockless Enumerator wrapper for the source
   decision (`cr_lazy_source`, `cr_lazy_source_seq`, `cr_lazy_endless_range`)
   and the eager emission reads the wrapper's receiver
   (`cr_lazy_source_node`), at the same depth so an inline literal keeps its
   freshness.

## Measurement

* 65-program `.lazy` subset: 11 PASS (was 10 at the immediate prior HEAD, 7 at
  the run baseline); 0 regressions, 0 new DIFF.
* 779-program `.first`/`.take`/`.lazy`/`.drop_while` subset: the only
  transitions are the gains below; 0 PASS regressions and 0 DIFFs.
* Gains (vs HEAD): `test_int_min_range_iteration` BUILDFAIL→PASS,
  `test_lazy_drop_while_each_slice`, `test_lazy_unfused_terminal`,
  `test_issue_2993`, `test_issue_2994`, `test_enum_terminal_chunk_zip_lazy`,
  `test_lazy_first_no_stage` REFUSED→PASS (7).
* Manifest delta: exactly those 7 plus two neutral re-emissions
  (`test_int_step_blockless_enumerator` BUILDFAIL held,
  `test_step_noarg_boxed_recv` PASS held).
* `scripts/crystal_agent_gate.sh` green; difference ledger
  `agree=177 refuse=18 diverge=0`.

## Residual / parked

* `issue_2932` stores the endless lazy chain in a local (`primes = ...lazy...`)
  and calls `first(5)` on the LOCAL: a stored Lazy needs a value/pin model; the
  chain walk sees the local write, not a terminal.
* `issue_3313_lazy_each_cons`/`issue_3323_lazy_var_each_cons` need a blockless
  `each_cons` on a Crystal Iterator (it requires a block) — no lazy spelling.
* `lazy_blockless_take_drop` needs `take`/`drop` as lazy stages over a
  PARAMETER source (`cr_lazy_source` still requires a literal/Range); accepting
  arbitrary array-typed sources was not measured this turn.

Counts at HEAD: **2,558 PASS / DIFF 35 / EXITDIFF 2 / BUILDFAIL 121 / REFUSED
6,443** (2,716 emitted of 9,159).
