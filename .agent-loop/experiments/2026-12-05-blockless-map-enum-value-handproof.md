# 2026-12-05 — blockless `map`: the Enumerator VALUE, hand-proven (n287)

Item: `test/poly_blockless_map_enum.rb` (BUILDFAIL). Handoff said "carry the
materialized `Enumerator.new(recv)` value" — that is the shape n286 rejected.
This note records what a working shape looks like, measured, so the emitter step
does not have to re-derive it.

**Where the dirty tree came from (measured at iteration 2).** This session's own
edits were gone when the file was re-read (mtime 20:28:45): the working tree held
a different, unfinished implementation of THIS item — `struct SpEnumVal`, the
carrier predicates at 18211–18330, a widened `cr_emit_self_return_wrap`, a
46-line arm at the blockless-`map` refusal (52109), the `.class` fold at 56189 and
a 46-line prelude block at 81236. That is the WIP the driver's handoff lists as
`M src/codegen_crystal.c`: the interrupted n287 turn's work, **not** a concurrent
agent — the only crystalizer session whose cwd is this checkout is this one
(`/proc/<pid>/cwd`), and the other live loop (`vss3d-builder`) works in
`/home/nelson/workspace/ruby/spinel/vss3d`.

**The stray manifest row is the DRIVER's, not an emission change.** After the
revert, the first full gate over the clean tree was red on exactly one row:
`test_poly_blockless_map_enum  e858ce8a… -> 2dbfd9fa…`. The tree's
`test/crystal_emission_manifest.txt` had been REWRITTEN at 20:39:41 — by the
driver's pre-turn reconcile step, which runs a delta corpus and whose
`crystal_corpus_delta.sh` calls `crystal_emission_manifest.sh generate` (that
`cp`s over the committed manifest), using the WIP-built `bin/spinel` (mtime
20:27); `driver.out` prints exactly that row under `=== manifest diff`. A manifest
describing a binary the tree no longer builds is not a change to review: restore
it with `git checkout --` and HEAD's own emission matches it again.

**RECONCILED at iteration 2 (this commit): the WIP was REVERTED, not landed.**
The driver's gate over it (`logs/gate-001.log`) is red on one leg only —
`crystal-emission-manifest: FAIL`, i.e. it changes emission without a regenerated
manifest — and the `bin/spinel` built from it still fails the target at the
untyped carrier: `t.cr:1896 'Array(Int64)#map' is expected to be invoked with a
block`. **0 PASS gain, gate red**, so a reconciliation turn must not adopt it.
`git checkout -- src/codegen_crystal.c` restores HEAD (which emits the program,
no refusal, and BUILDFAILs at that same Crystal error — the baseline status), the
rebuild reproduces it, and the full gate over the clean tree is in this commit's
message. The WIP patch is kept at `/tmp/opencode/reconcile/n287-blockless-map-wip.patch`
(volatile) — its 13 hunks are the site map above and the runtime shape worth
keeping is §2 here, so the next attempt can be written from this note rather than
from the patch. `h[:k]` remains the carrier the emitter must recognize.

## 1. What CRuby 4.0.9 answers (measured, `ruby -v` 4.0.9)

For `e = [3,1].map` and `e = h[:k].map`:

| expression | CRuby |
| --- | --- |
| `e.class` | `Enumerator` |
| `e.to_a` | the SOURCE elements (`[3, 1]`) |
| `e.each { }` | the MAP RESULT (`[4, 2]`), block run over the source |
| `e.map { }.to_a` | `[4, 2]` |
| `p e` | `#<Enumerator: [3, 1]:map>` |

So a materialization is possible but must carry the pending method; Crystal's
`Enumerable#map` is a `NoReturn` without a block and `Iterator#to_a` would be
`[]` before `each` runs — n286's *conclusion* (a value model, not a
materialization) stands even though its stated reason (`Enumerator.new(recv)`
supplies no `each`) does not: `Enumerator.new(<array>)` DOES iterate the source.
The value surface — `to_a`, `class`, `inspect`, the `each` answer and the op
order — is what needs the model.

## 2. The runtime value, byte-proven

Hand patch of the emitted program (`/tmp/opencode/n287/t7.cr`): `crystal build
--release` + run is **byte-identical to CRuby** for the whole test. Shape:

```crystal
def sp_enum_ruby_name(v) : String        # Array/Hash/Range/SpStr/String/SpValue…
def sp_enum_elems(src) : Array           # a Hash answers its [k, v] pair Arrays
def sp_enum_each_op(src, op : String)    # runs `src.<op>` with the block, or
                                         # Ruby's NoMethodError for an unknown op
struct SpEnumV(S)
  def to_a : Array                       # sp_enum_elems(@src)   — Ruby, not Iterator#to_a
  def each(&)                            # dispatches the PENDING op, answers its result
  def each                               # self  — Ruby answers the Enumerator, Crystal's nil
  def inspect(io)                        # "#<Enumerator: #{name}:#{@op}>"
end
```

Emitted sites become `SpEnumV.new(<source>, "map")`, the block forms of
`select`/`reject`/`find_all`/`map`/`collect` on a union source become
`sp_enum_each_op(<source>, "op") do … end`, and the value-position untyped
`h[:k].each` needs the self-return wrap (`(h[:k]).tap { |r| r.each do … end }`).

Traps found while proving it (each was a real failure):

1. **Block forwarding cannot be threaded through helper signatures.**
   `sp_enum_elems(src, &)` / `sp_enum_dispatch(src, op, &)` compile only for some
   source types; others give *`wrong number of block parameters (given 1,
   expected 0)`*. Forwarding must live directly inside each `is_a?` arm.
2. **`case src when Hash` makes a dead arm untypeable** for a source that is
   `Array(SpStr) | Nil` or `SpGlob | Array(Int64)` (`.sum` on `Nil`, `+` on
   `SpGlob`). Use an `if src.is_a?(X)` chain, which is dead-code eliminated.
3. **`sp_enum_elems(src) : Array(SpValue)` fails** when the source's element is
   `String | SpStr | Nil` / `SpValue | Int32` — the elements must be boxed
   through `sp_box` (or the signature left loose).
4. `.class` on the value must fold **statically** to `SpClassName.new(
   "Enumerator")`; widening `sp_ruby_class_name` touches the unconditional
   prelude and re-emits every program.

## 3. Emitter seams the change needs (line numbers at f6c8a5f78)

- `cr_blockless_enum_sel` (17986) → widen to `map`/`collect`, peel
  `NK_BeginNode`/`NK_StatementsNode`, and gate on a carrier (else `x = "s";
  x.map` — a String — would print Enumerator). Used by the `.class` fold at
  55955.
- `cr_emit_self_return_wrap` (36661) → its gate accepts only `ty_is_array`,
  `TY_HASH`, `TY_RANGE` or `cr_local_is_array_lit`; `h[:k]` matches none, so the
  value-position `each` answers Crystal's nil instead of Ruby's receiver.
- `cr_blockless_enum_iter_row` → `cr_blockless_pair_iter_p` is Tuple-pair-only,
  so the untyped `h[:k].each { |l| }` binds `SpValue` from a
  `Hash(String, Array(Int64))` element and the body dies with *`undefined
  method '<<' for SpValue`*.
- `cr_emit_call_special`, before the `cr_emit_poly_call` fall-through (53592),
  is where the value and the union block arms must sit (the blockless-`map`
  refusal is the `else` at ~51924).

## 4. Carrier gate: measured facts

`h[:k]` (index read of a Hash literal whose values are Arrays) is **not** boxed:
it emits the concrete `Array(Int64)`. But `c ? [3,1] : "s"` **is** boxed
(`sp_box(3)`), so a carrier predicate built on `cr_node_is_spvalue` alone
regressed the baselined PASS `test_boxed_float_array_empty_sum` PASS → REFUSED.
The working predicate is shape-based:

- container kind (`ty_is_array || ty_is_hash || kind == TY_RANGE`), or
- container LITERAL (`cr_recv_is_array_lit` / `cr_recv_is_hash_lit`, and
  `cr_recv_is_array_lit` also accepts an `IfNode` whose arms are literals), or
- a `[]` read of a hash literal whose VALUES are array literals, or
- a single-write local traced with `cr_local_single_write_value` to any of those,

and must EXCLUDE a boxed/poly carrier (`cr_recv_boxed`, `cr_user_method_ok`,
`ty_is_obj_array`) because a boxed source's element type is not known statically.

Measured cost of the emission so far (old binary, 35-program manifest delta from
the widened `.class` fold + `tap` wrap): **29 PASS / 6 BUILDFAIL**, the 6 being
`test_boxed_random_argf`, `test_gc_ivar_set_receiver_root`,
`test_hash_each_pair_block_param_body`, `test_issue_3078`,
`test_stored_filter_enumerator_with_index` (all also BUILDFAIL at HEAD) and
`test_boxed_float_array_empty_sum` (the one regression, fixed by the exclusion
above). The blockless-`map` refusal lift turns three REFUSED programs into
BUILDFAIL: `test/blockless_enum_to_a_ignores_block`,
`test/enum_with_index_map`, `test/enumerator_each_blockless_self`.
