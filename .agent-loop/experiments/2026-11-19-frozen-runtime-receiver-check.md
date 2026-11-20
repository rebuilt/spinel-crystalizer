# 2026-11-19 — n5i: the RUNTIME frozen check on a container mutator

## Hypothesis (from the handoff)

`cr_scan_container_freeze` turns the frozen-container model on for a WHOLE
program only when every container mutation in it is one the emitter checks, so a
single unclaimable mutator refuses the program. n5h's two PROOF-based models (a
tracked local every write of which is `<container>.freeze`; a receiver that IS
`<container>.freeze`) cannot reach a mutator on an ordinary container. The
handoff's item: claim the **zero-argument** mutators with
`SpFrz.check(<recv>).name`, and leave the names with arguments vetoed, "because
the arguments must evaluate before the check (Ruby's order) — do not reorder".

## Experiment 1 — the veto census (which mutators veto, and how often)

From the loop's run `20261119-162741`: 6,878 refused programs, **158** whose
obstacle list mentions `freeze` (`/tmp/opencode/n5i/frz153.txt`). For each, the
`[frz] scan` debug line (a temporary print, since removed) plus the mutator names
in the program give the veto table (`/tmp/opencode/n5i/vetos.tsv`):

| scan state | programs | meaning |
| --- | --- | --- |
| `has=1 unchecked=1` | 103 | a container `freeze` AND at least one unclaimable mutator |
| `has=0 unchecked=1` | 35 | an unclaimable mutator, no container `freeze` at all |
| `has=0 unchecked=0` | 20 | no mutator veto — the `freeze` obstacle is elsewhere |

Vetoing mutator names, by frequency over those 158: `<<` 72, `shift` 52,
`concat` 20, `delete` 16, `push` 12, `delete_if` 9, `merge!` 8, `pop` 7,
`update` 6, `select!` 6, `replace` 6, `unshift` 5, `slice!` 5, `delete_at` 5,
`reject!` 4, `keep_if` 4, `insert` 4, `filter!` 4, `compact!` 4, `rehash` 2,
`flatten!` 2, `default=` 2. Almost every one is either ZERO-argument or takes
arguments a literal/variable supplies — which is what experiment 2 measured.

## Experiment 2 — Ruby's order at an argument that HAS an effect

`/tmp/opencode/n5i/order.rb`, CRuby 4.0.9:

```
def side; puts "  side ran"; [9]; end
a = [1, 2].freeze
show("concat(arg)") { a.concat(side) }        # -> "  side ran" then FrozenError
show("<<(arg)")     { b << side[0] }          # -> "  side ran" then FrozenError
show("slice!(arg,1)") { c.slice!(side[0], 1) }# -> "  side ran" then FrozenError
show("insert(arg,7)") { d.insert(side[0], 7) }# -> "  side ran" then FrozenError
show("Hash#merge!(arg)") { e.merge!(hside) }  # -> "  hside ran" then FrozenError
show("empty shift") { [].freeze.shift }       # FrozenError: can't modify frozen Array: []
show("empty clear") { [].freeze.clear }       # FrozenError (empty receiver, same check)
show("empty Hash#merge!") { {}.freeze.merge! }# FrozenError: can't modify frozen Hash: {}
show("sort!") { [3,1,2].freeze.sort! }        # FrozenError
show("delete_if {}") { j.delete_if { puts "  block ran" } }   # NO "block ran"
show("map! {}") { m.map! { puts "  map block" } }             # NO "map block"
```

So Ruby evaluates the **receiver, then the arguments**, and only then runs
`rb_ary_modify_check` / `rb_hash_modify_check` as the first step of the method
BODY. The check therefore precedes the block and precedes any work, and it fires
on an empty receiver too.

Consequence for `SpFrz.check(recv).name(args)`: Crystal evaluates receiver,
arguments, call, so the check lands **one step earlier than Ruby's** — in front
of the argument evaluation. That is invisible exactly when evaluating each
argument has no observable effect, so the arm requires every argument to pass
`cr_frz_operand_pure` (a literal, a plain read, or a container literal of those)
and refuses a splat, keyword-hash or block-pass argument, whose conversion the
call's own syntax carries. The handoff's "do not reorder" is honoured by
refusing what would reorder, not by refusing every argument.

## Experiment 3 — would the ZERO-ARGUMENT-only claim have bought anything? (no)

Same tree with one added line in `cr_frz_checked_mutator`:

```c
if (argc != 0 || nt_ref(g->nt, id, "block") >= 0) return 0; /* zero-arg only */
```

rebuilt and run over the corpus manifest: **2,281 programs emitted, byte-identical
to HEAD's manifest** (`/tmp/opencode/n5i/man.zeroarg.txt`) — the narrower claim
changes NOTHING. The general form emits 2,284; all three newly-emitting programs
are argument- or block-bearing: `a.slice!(0, 1)` (two literal args),
`a.concat(x)` (one local), `map! { … }` (a block). This is why the landed
predicate is the general one.

## Change (landed)

- `cr_frz_block_mutator_name` — the names whose blockless form answers an
  Enumerator (`map!`, `collect!`, `select!`, `filter!`, `reject!`, `keep_if`,
  `delete_if`, `sort_by!`, `transform_keys!`, `transform_values!`), claimed only
  WITH a block (measured above: the check still comes before the block);
- `cr_frz_checked_mutator` — the one predicate the scan and the emitter both
  read: a container mutator name, a receiver whose analyzer type is a container
  (or an object array), no program method of the name, no blockless
  Enumerator-form name, no splat/keyword/block argument, every argument pure;
- `g->frz_check_recv` + the `cr_emit_expr` wrapper (`cr_emit_expr_raw` is the old
  body): the check rides the RECEIVER'S EMISSION, keyed on its node id, saved and
  restored around the call. `cr_emit_recv` was the wrong hook — `a.slice!(0, 1)`
  emits `sp_slice_bang2(a, 0_i64, 1_i64)`, with the receiver inside the helper's
  argument list, so the check has to be inside whatever spelling the call's arm
  picks (plain `.name`, helper argument, bind temp, widening lift);
- a new `cr_emit_call` arm AFTER `cr_frz_hash_mutator`, `cr_frz_index_store` and
  `cr_frz_static_array_mutator`, so already-claimed programs emit byte-identically
  (a statically frozen Array keeps the typed `SpFrz.raise_frz` spelling, which
  covers calls Crystal could not compile at all).

## Result

Manifest delta exactly **3 programs, all previously refused** (2,281 → 2,284
emitted / 9,159) — no baselined program changed its emission, so nothing that
passed can now differ:

| program | before | now | why |
| --- | --- | --- | --- |
| `test/array_frozen_slice_bang` | REFUSED | **PASS** | byte-identical (`int slice!`, `str slice!`) |
| `test/array_concat_typed_nil_operand` | REFUSED | DIFF | unrelated seam: `x = rows[2]` on `rows = [[3]]`; CRuby answers nil and `a.concat(nil)` raises TypeError, the typed read raises `IndexError` (the parked nil-extension read). Inventory row OWED at the next adoption |
| `test/map_bang_fresh_receiver` | REFUSED | BUILDFAIL | unrelated seam: `sp_match_p(/\A\d/, s)`, `expected argument #2 to be String, not (Array(String | Nil) | String)` — the same block-parameter union n5h named |

A standalone probe (`/tmp/opencode/n5i/p1.rb`: shift on a frozen Array, `sort!`,
`<<`, a Hash `[]=`, a frozen `<<`, `map!`) runs byte-identical to CRuby. The
freeze bucket (all 158 programs, all REFUSED in the committed baseline) re-ran:
**1 PASS / 1 DIFF / 1 BUILDFAIL / 155 still REFUSED**, 0 PASS regressions.
Gate green: reject-test PASS, manifest PASS (2,284 emitted), inventory clean at
32 rows, ledger agree=129 refuse=16 diverge=0. No new ledger case: the corpus
program is this rung's guard.

## Bucket after n5i (measured with the new binary)

Of the 155 still refused, 20 have a SOLE obstacle and 10 of those are a `freeze`
refusal, in two named families:

| message | programs |
| --- | --- |
| `Crystal has no freeze; a Hash is not frozen at runtime` | `hash_dup_recursive_poly_param`, `merge_boxed_source_block_through_param`, `rbs_hash_return_box`, `struct_block_constant_init` (the last stays refused on purpose: `cr_inside_struct_new_block`) |
| `Crystal's Object has no such method` | `array_concat_operand_order`, `array_concat_shared_operands`, `begin_rescue_array_body`, `each_with_index_map_interp_handle`, `poly_slice_bang_recv_root`, `string_concat_multi_handle` |

The two `array_concat_*` ones are the IMPURE-argument shape (an operand whose
`to_ary` mutates a global), `poly_slice_bang_recv_root` is the POLY receiver, and
`begin_rescue_array_body` / `each_with_index_map_interp_handle` /
`string_concat_multi_handle` are the parked mutable-String handle model.

## Probe of the two remaining generalizations (`/tmp/opencode/n5i/probes.log`)

One build, gates read from the environment so the manifests are comparable:
`SPINEL_EXP_IMPURE` (skip `cr_frz_operand_pure`), `SPINEL_EXP_POLY` (accept a
POLY/UNKNOWN receiver too). Both gates are read by the scan AND the emitter, so
the manifest is a real emission, and each variant's programs were then run:

| relaxation | programs emitted | newly emitting | measured status |
| --- | --- | --- | --- |
| none (landed) | 2,284 | — | 1 PASS, 1 DIFF, 1 BUILDFAIL |
| `POLY` receiver | 2,284 (**+0**) | none | — dead end: every reachable mutator receiver is already a container kind |
| `IMPURE` arguments | 2,289 (**+5**) | `array_concat_operand_order`, `array_concat_shared_operands`, `each_with_index_map_interp_handle`, `merge_boxed_source_block_through_param`, `poly_slice_bang_recv_root` | **1 PASS** (`poly_slice_bang_recv_root`), 4 BUILDFAIL at their next seam |
| both | 2,289 | as `IMPURE` | the POLY relaxation adds nothing |

`SPINEL_EXP_IMPURE` checks the receiver BEFORE evaluating the arguments, which is
NOT Ruby's order, so its PASS is only an upper bound: a faithful version must bind
each argument in a temp inside the parenthesised sequence the frozen arms already
use, `(t = <arg>; SpFrz.check(<recv>).name(t))`, so the argument's effect runs
first and only then the check (the handoff's own prescription). That is item n5j,
with `POLY` measured dead and the four BUILDFAILs as its exposure budget. The
probe lines were removed; the tree was rebuilt from the landed source and its
manifest re-checked (2,284 emitted, PASS).
