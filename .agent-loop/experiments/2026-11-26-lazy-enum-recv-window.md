# 2026-11-26 — a blockless-`each` VALUE feeding a window/pair step (iteration 96)

## Item

M3 frontier. Re-screened all 92 BUILDFAIL rows of the adopted run
`20261125-221854` at HEAD (`8714db64d`): **85 live build errors**, the largest
first-error cluster still ONE 2-program pair (`Hash(…)#[]=` value kind — the
parked mutable-String-identity family), 83 singletons. Chosen row:
`test/enumerator_blockless_regroup.rb` (first error
`expected argument #1 to 'sp_each_slice_enum' to be Array(T), not
Range::ItemIterator(Int64, Int64)`).

## Measurement 1 — the program has TWO independent seams, both spelling gaps

```
$ bin/spinel --target crystal test/enumerator_blockless_regroup.rb -S > a.cr
$ crystal build --release -o a.bin a.cr
 1869 | p(sp_each_slice_enum(((1_i64..3_i64).each()), 2_i64).to_a.to_a())
      |   expected argument #1 to 'sp_each_slice_enum' to be Array(T),
      |   not Range::ItemIterator(Int64, Int64)
```

After hand-patching that line to `sp_each_slice_enum(((1_i64..3_i64).each()).to_a, 2_i64)`:

```
 1870 | p([1_i64, 2_i64, 3_i64].each().each_with_index().to_a())
      |   'Indexable::ItemIterator(Array(Int64), Int64)#each_with_index' is
      |   expected to be invoked with a block, but no block was given
```

After also patching that line to `[1,2,3].each().to_a().each_with_index().to_a()`:
the build is CLEAN and the answer is **byte-identical to CRuby** (7 lines:
`[[1, 2], [3]]`, `[[1, 2], [2, 3]]`, `[1, 2, 3, 1, 2]`, `[3, 2, 1]`,
`[[1, 2], [3]]`, `[[1, 0], [2, 1], [3, 2]]`, `[1, "x", 1, "x", 1]`).

## Hypothesis (the discriminating question)

Ruby's blockless `each` answers an **eager Enumerator**: every Enumerable step
sees the whole collection. The emitter's spelling of that value is Crystal's
**lazy `Iterator`**, and the window/pair arms only claim an *Array-typed*
receiver, so the step is emitted onto the iterator, where Crystal has neither a
blockless `each_with_index` nor the Array-shaped `sp_each_slice_enum`.

The two lines fail differently, so the receiver's analyzer kind must differ:
`Array#each` (blockless) is typed TY_ENUMERATOR (no arm claims the step at all →
plain pass-through), while `Range#each` (blockless) is typed an ARRAY kind (the
window arm fires, but `cr_emit_recv` spells an iterator; the pair arm does not
fire — cause not yet established). **Probe needed**: print `comp_ntype` of the
receiver at both arms for the shapes

```
p([1,2].each.each_with_index.to_a)      # Array source, pair step
p((1..3).each.each_with_index.to_a)     # Range source, pair step
p((1..3).each.each_slice(2).to_a)       # Range source, window step
p({1=>2}.each.each_with_index.to_a)     # Hash source, pair step
```

## Design (to be confirmed by the probe)

Emit `.to_a` on the receiver spelling when the receiver is a **blockless
iterator-valued call** (`each`, `each_index`, `times`, `upto`, `step`, `cycle`,
`reverse_each`, the String enumerators, …), i.e. when the value the emitter
spells is Crystal's `Iterator` and not an `Array`; and let the blockless pair
arm (`each_with_index`/`each_index`) claim such a receiver the way it already
claims an Array one. The gates stay shape-based (a CALL receiver with no block),
so a stored enumerator (`e = [1,2,3].each`, already the runtime `Enumerator`
wrapper from phase 883) and every literal-source chain keep today's spelling —
every program the widened arm newly claims is a program that BUILDFAILs today,
which is what makes the step regression-safe.

## Rejected / noted

* The `Hash#[]=` 2-row cluster, the `sp_box`/`SpValue::Raw` rows, the
  class-value rows (`ancestors`/`include`/`reverse` on `X.class`) and the
  `method(:x)` rows are the parked value models — not picked.
* `test/enumerator_blockless_regroup`'s remaining lines (`cycle`, `reverse_each`,
  `a.cycle` over `[1, "x"]`) already build today; only the two lines above do not.

## Rejected design

Materializing EVERY lazy receiver in `cr_emit_recv` (so `recv` is an Array
before any arm sees it) builds the target but hangs any program that keeps the
value lazy and drains it with `next` (`n = (1..10).each; … n.next` over an
infinite `cycle`/`step` source) — the exact hazard phase 3590 recorded. It also
re-emits 26 programs to answer steps the emitter already materializes.

## Landed

`cr_recv_lazy_enum_value(g, recv)`: true when the **receiver** of the step is a
blockless `each`-family CALL — `[1,2].each`, `(1..3).each`, `h.each_value`,
`1.step(3)`, `s.each_char`, `1.upto(3)`, `n.times`, `cycle`, `chars`/`bytes`/
`lines`, … (18 names). The step names stay arm-local: the predicate answers only
"is this value Ruby's eager Enumerator, spelled as Crystal's lazy Iterator".
`each_slice`, `each_cons`, `with_index` and `each_with_index` are deliberately NOT
iterator names in the list — `cr_recv_lazy_window` already materializes a window
or `with_index` receiver, and a second `.to_a` would nest the value.

Two arms take it, both in `cr_emit_poly_call` (a probe of the analyzer's types is
what found them: a blockless `Array#each` is `TY_ENUMERATOR` and a blockless
`Range#each` `TY_INT_ARRAY`, both `TY_POLY` at the step, so
`cr_emit_call_special`'s Array-typed twins never see these calls):

* the blockless `each_with_index`/`each_index` pair arm →
  `Enumerator.new(<recv>.to_a.each_with_index.to_a)`;
* the `each_slice`/`each_cons` window arm → `sp_each_slice_enum((<recv>.to_a), n)`.

`.to_a` IS Ruby's eager answer, so no value semantics move: a blockless
`[1,2,3].each.each_slice(2)` is `[[1, 2], [3]]` in Ruby.

A **stored** enumerator (`e = [1,2,3].each`) needed no work: it is already the
runtime `Enumerator` wrapper (phase 883). Probed directly —
`c = [1,2,3].each; p c.each_with_index.to_a` — and it builds and agrees with
CRuby with no local-tracing code, which is why the predicate stays a one-node
test on the receiver.

## Result

```
$ printf '%s\n' test/enumerator_blockless_regroup.rb test/int_step_rational.rb > /tmp/subset.txt
$ bash scripts/crystal_corpus.sh /tmp/subset.txt /tmp/subset 4
    PASS test/enumerator_blockless_regroup (49 ms)
    BUILDFAIL test/int_step_rational
$ bash scripts/crystal_emission_manifest.sh generate
crystal-emission-manifest: wrote test/crystal_emission_manifest.txt
  (9159 programs, 2423 emitted, 6736 refused)
$ git diff --stat test/crystal_emission_manifest.txt
 test/crystal_emission_manifest.txt | 4 ++--      # TWO rows, named below
$ bash scripts/crystal_agent_gate.sh
GATE: green
```

The manifest delta is exactly two rows:

- `test_enumerator_blockless_regroup` — the target, **BUILDFAIL → PASS**,
  byte-identical to CRuby, no new DIFF.
- `test_int_step_rational` — line 27, `p 1.step(3, Rational(1, 2)).each_slice(2).to_a`,
  the same shape as the target's with a Rational step, so it now takes the new
  arm:
  `sp_each_slice_enum((1_i64.step(to: 3_i64, by: sp_rat_v2(1, 2))), 2)` →
  `…step(…, by: sp_rat_v2(1, 2)).to_a)`. Its first error moves from Crystal's
  own `steppable.cr:76 … self + (step - step)` to
  `expected argument #1 to 'Int64#+' to be … not SpRational` — the same parked
  Rational-arithmetic gap, one frame earlier. It stays **BUILDFAIL**: neutral,
  no PASS lost, no new DIFF.

Head therefore expects **2,303 PASS / DIFF 34 / EXITDIFF 2 / BUILDFAIL 84 /
REFUSED 6,736** (the live-at-HEAD counts for run `20261125-221854` plus this
gain; the committed claim line still names the run itself).

Three nearby rows were measured and left alone:
`test_hash_block_local_scope_and_singleton_loop` (`e1.rewind` on the value) and
`test_tail_iter_receiver_more` (`sum.to_a`, a step the gate does not claim)
still build-fail at that next seam; `test_range_each_to_a` keeps its PASS with
its own `.each` materialization because the new predicate does not fire for it.

## Process note (why the first manifest read was wrong)

The first `crystal_emission_manifest.sh generate` in this session appeared to
change nothing, and `git status` seemed to agree, so the plan was to land a
one-row delta. Re-running `generate` in the foreground printed
`wrote test/crystal_emission_manifest.txt` and `git diff` named **two** rows —
the first read was the gate's own `check` summary line, not a generate. The
blast radius is what `generate` + `git diff` say, read after the edit; a status
line through a pipe is not a review.

## The exact emission delta (both changed lines, target)

```
$ bin/spinel --target crystal test/enumerator_blockless_regroup.rb -S > now.cr
$ diff /tmp/screen/work/test_enumerator_blockless_regroup.cr now.cr   # HEAD vs now
1869,1870c1869,1870
< p(sp_each_slice_enum(((1_i64..3_i64).each()), 2_i64).to_a.to_a())
< p([1_i64, 2_i64, 3_i64].each().each_with_index().to_a())
---
> p(sp_each_slice_enum(((1_i64..3_i64).each().to_a), 2_i64).to_a.to_a())
> p(Enumerator.new([1_i64, 2_i64, 3_i64].each().to_a.each_with_index.map { |pair| [pair[0], pair[1].to_i64] }.to_a).to_a())
```

Nothing else in the program moved: `[1,2,3].each.cycle.first(5)` and
`.each.reverse_each.to_a` already materialized through the existing
`cr_recv_lazy_window_chain` arms, which is why the manifest delta is one line
here and one line in `test_int_step_rational`. The two `getenv("CR_DBG_TY")`
probes used to locate the arms were removed before the commit; regenerating the
manifest after that removal produced a byte-identical file, and the final gate
run (build included) is green:

```
crystal-reject-test: PASS
crystal-emission-manifest: PASS (9159 programs, 2423 emitted, 6736 refused)
crystal-diff-inventory: PASS (33 DIFF programs classified)
crystal-difference-test: PASS (agree=132 refuse=17 diverge=0)
GATE: green
```
