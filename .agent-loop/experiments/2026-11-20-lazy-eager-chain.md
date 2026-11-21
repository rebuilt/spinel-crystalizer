# 2026-11-20 — `lazy`: Ruby's Enumerator::Lazy has no lazy enumerable behind it (iteration n11)

## Question

The whole-corpus refusal histogram puts `method 'lazy' is not in the Crystal
subset` at 6 SOLE-obstacle programs. The handoff's ranked question: WHICH
receiver asks, and does the chain need the lazy-reduce model (stages staying
lazy, `first(n)`, `to_a`) or does it extend iteration 767's "`.lazy` on the
zero-argument `step` iterator is identity" spelling?

## Census (measured, not assumed)

Filtered by source text first — `grep -l lazy $(bash scripts/crystal_corpus_list.sh)`
= 80 programs, 0.1 s. Ran each through `SPINEL_CRYSTAL_WHYS=1 bin/spinel
--target crystal <f> -S` at `-P 24`, kept the `spinel-crystal-why:` lines,
deduplicated per program: 26 of the 80 are sole-obstacle programs, 6 of those
sole on `lazy`:

| program | shape |
| --- | --- |
| `test/issue_2996` | `[].lazy.map{}.to_a`, `.lazy.to_a`, `.lazy.first(2)`, `.lazy.select{}.first(2)` |
| `test/issue_3127` | `.lazy.compact.to_a`, `.lazy.zip([..]).to_a`, `.lazy.map{}.to_a` |
| `test/issue_3128` | `.lazy.select{}.first(2)`, `.lazy.reject{}.to_a` |
| `test/lazy_method_block_local` | the chain is a METHOD TAIL; the caller runs `.to_a`/`.first` |
| `test/lazy_to_a_beside_user_to_a` | the chain is held in LOCALS (`lazy = [1,2,3].lazy`, `kept = src.reject(&:even?)`), plus `.force` |
| `test/array_lazy_each_block` | `a.lazy.each { }` (Ruby answers the receiver), a gap store `c[4] = 9` |

All six ask on an ARRAY (or Hash) literal or a local bound to one — never an
iterator, so this is not 767's shape. The other reason string in the bucket,
"Crystal's Range has no lazy…" (`cr_missing_method`'s `TY_RANGE` row), is a
different, already-named refusal.

## The toolchain fact that decides the design

The handoff's premise — "Crystal has `Enumerable#lazy` (answering `Lazy`)" — is
FALSE on this toolchain:

```
$ crystal --version           # Crystal 1.19.1 (2026-01-20), LLVM 22.1.8
$ crystal eval 'p [1,2,3].lazy.class'
error: undefined method 'lazy' for Array(Int32)
$ crystal eval 'require "enumerable/lazy"; ...'
error: can't find file 'enumerable/lazy'
$ grep -rn 'Lazy' $CRYSTAL_PATH/enumerable.cr $CRYSTAL_PATH/iterator.cr   # no hits
$ grep -rn 'def lazy' $CRYSTAL_PATH/**/*.cr                              # only Atomic#lazy_get/set
```

So there is NO lazy enumerable to route to: no `Enumerable::Lazy`, no
`Lazy#force`, nothing. A faithful `Enumerator::Lazy` would be a runtime class
written from scratch (stages, terminals, `each`-answers-the-receiver, `size` =
nil for a chained lazy). The cheap, and — for a chain that materializes —
exactly-equivalent, route is the EAGER one: the lazy value's whole purpose is
the Array its terminal builds, so if every consumer of the chain materializes
it, `lazy` is the receiver itself.

## Experiment 1 — is the eager spelling expressible with landed machinery?

Wrote each program's eager equivalent (`a.lazy.map{}.to_a` → `a.map{}`,
`[].lazy.select{}.first(2)` → `[].select{}.first(2)`, …) and ran
emit → `crystal build --release` → byte-diff against live CRuby:

| eager program | result |
| --- | --- |
| e2996 (issue_2996's chain, eager) | **SAME** |
| e3127 | **SAME** |
| e3128 | **SAME** |
| mblocal (lazy_method_block_local, chain inline) | **SAME** |
| gap2 (`c = a.each{}` alias + `c[4] = 9`) | SAME |
| g4 (`p r` added to gap2) | **IndexError crash** |
| usertoa (`lazy_to_a_beside_user_to_a`, chain in locals) | **REFUSED**: "an index read on a `do ... end` block call" (`lazy.map{}.first` → the `end[...]` trap) |
| eachblk (`array_lazy_each_block`, chain eager) | **IndexError crash** (the gap store after `p r` — g4's shape) |

Conclusion: 3 of the 6 are reachable by the eager chain alone;
`lazy_method_block_local` needs an interprocedural walk (the chain escapes as a
method's return value) and `lazy_to_a_beside_user_to_a` needs the `end[...]`
trap plus `.force`; `array_lazy_each_block` hits a PRE-EXISTING gap-model crash
(`p` the alias, then store past the end) that reproduces without any `lazy`.

## Experiment 2 — which names may the chain use?

Every candidate stage/terminal, eager, one program per name (`a = [3,1,2]`),
through emit + `crystal build` + CRuby diff. SAME = usable:

* materialize: `to_a` `entries` `first` `first(n)` `last` `to_h` `sort`
  `sort_by` `min` `max` `sum` `reduce` `inject` `count` `include?` `none?`
* stage: `map` `collect` `select` `filter` `find_all` `reject` `uniq`
  `compact` `zip`
* REFUSED eagerly (the analyzer lowers these through its Enumerable template,
  `__enum_min_by__0` …, which the backend refuses): `min_by` `max_by` `find`
  `any?` `all?` `one?` `partition` `group_by` `tally` `flat_map`
  `collect_concat` `filter_map` — left out of the lists, so the program keeps
  its `lazy` refusal instead of a confusing helper refusal.

Excluded on semantics, not on measurement: `size`/`length` (a CHAINED Lazy
answers nil where the Array answers its length), `force` (a Lazy-only name,
Crystal has no `Array#force` — it would be a build error), `each`/
`each_with_index`/`with_index`/`each_slice` (they answer the RECEIVER, and the
measured gap-model crash is exactly that alias), `next`/`peek`/`rewind`.

## Landed

`src/codegen_crystal.c`, three helpers beside the window-chain helpers plus one
arm in `cr_emit_call_inner`:

* `cr_lazy_consumer` (terminal / stage / escapes), `cr_lazy_stage_needs_block`,
  `cr_lazy_source` (2 = a literal the expression itself builds, 1 = a local
  whose ONE write is a literal, 0 = anything else), and
  `cr_lazy_chain_materializes`, which walks `g->parent` from the `lazy` node
  through `map`/`select`/… links (each taking the chain as its RECEIVER, no
  safe-nav) until a terminal.
* the arm: a 0-argument, blockless `lazy` with no program method of the name,
  on a literal collection (or a local whose one write is one), whose whole
  chain materializes, emits as `cr_emit_recv(recv)` — the receiver itself.
  `lazy` straight to `to_a`/`entries` additionally requires the FRESH literal:
  Ruby answers a new Array there, and a local read IS the source.
* a named refusal for every other 0-argument `lazy`, placed after
  `cr_missing_method` (so a Range receiver keeps its existing "Crystal's Range
  has no lazy" text) and worded exactly like the allowlist gate's own message,
  so no ledger text moves. Without it the exposure program fell through to the
  "a poly receiver defers to dynamic dispatch" allowance and emitted
  `{ :a => 1 }.to_a().lazy().map()` — a BUILDFAIL, because the analyzer rewrites
  a Hash pair `map` into `to_a.lazy.map` and the rewritten receiver is no
  longer a literal.

## Result

```
test/issue_2996   REFUSED -> PASS  (byte-identical to live CRuby)
test/issue_3127   REFUSED -> PASS
test/issue_3128   REFUSED -> PASS
test/array_lazy_each_block        REFUSED (stays; now named, not a BUILDFAIL)
test/lazy_method_block_local      REFUSED (chain escapes as a method tail)
test/lazy_to_a_beside_user_to_a   REFUSED (chain held in locals)
```

Emission manifest delta is EXACTLY those three programs (2,297 → 2,300 emitted,
6,862 → 6,859 refused; `test_array_lazy_each_block` keeps its `-` row). No other
program's emitted text changed, which also proves no baselined PASS program
emits `lazy` — nothing could, since Crystal defines no `lazy` at all.

## Recorded debts

* `array_lazy_each_block`: the gap-model widening stops working once the alias
  is PRINTED (`g4`: `r = a.each{}` + `p r` + `c[4] = 9` crashes with no `lazy`
  in sight). That is the nil-extension rung's hole, not a lazy one.
* `lazy_to_a_beside_user_to_a`: `lazy.map{}.first` is the `end[...]` trap
  (iteration 231's named refusal), and `.force` has no Array spelling.
* A faithful `Enumerator::Lazy` VALUE (printed, stored, `size`-asked,
  `each`-answered-the-receiver) is still unmodelled: it needs a runtime lazy
  class, since this Crystal ships none.

## Verification

`bash scripts/crystal_agent_gate.sh` green (build, refusal gate, manifest
9,159 / 2,300 / 6,859, inventory 34 rows, ledger agree=129 refuse=16
diverge=0). Then the whole 80-program census through the corpus harness
(`bash scripts/crystal_corpus.sh /tmp/opencode/iter-n11/lazy.txt <run> 16`):
baseline 4 PASS / 76 REFUSED, new tree 7 PASS / 73 REFUSED — **exactly 3
transitions of 80**, all three REFUSED→PASS, no BUILDFAIL, no DIFF, no PASS lost.
