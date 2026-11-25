# 2026-11-25 (iteration 64): unwrap the `SpBox` in the boxed compare (item A)

## Question

`test/poly_compare_recv_before_operand` is the one `fixable` DIFF row (33 rows
total). Three of its lines answer `nil` where CRuby answers `-1`; all three are
`<=>` with a POLY slot as the receiver, e.g.

```ruby
class Holder
  def initialize; @a = mka(1); end
  def cmp; @a <=> (@a = mka(5); mka(5)); end
end
```

which emits `sp_cmp_nil_any(@a, (@a = sp_box(mka(1_i64), …)))`. Does unwrapping
the `SpBox` that `sp_box(v : Array(T))` leaves INSIDE `SpValue#raw`, per side and
independently, make the program byte-identical to CRuby?

## Hypothesis and mechanism

`sp_box(v : Array(T))` is `SpValue.new(SpBox.new(v))`; a scalar box is
`SpValue.new(v)` with no `SpBox` at all. `sp_cmp_any` unwrapped `SpValue#raw`
and nothing else, so the pair it finally dispatches on is ASYMMETRIC —
`SpBox(Array(Int64 | String))` against the bare `Array(Int64 | String)` that the
reassignment expression answers. Neither the element-wise `Array` arm (which
exists) nor a scalar arm matches; the fall-through `sp_cmp_user` answers Ruby's
nil for a pair with no `<=>`, where `Array#<=>` answers `-1`.

## Experiment 1 — patch the emitted file (cheapest discriminating program)

```sh
bin/spinel --target crystal test/poly_compare_recv_before_operand.rb -S > prog.cr   # stderr kept out
python3 -  # replace the three-way pair test at the top of sp_cmp_any with:
#   x = x.raw if x.is_a?(SpValue)
#   y = y.raw if y.is_a?(SpValue)
#   x = x.val if x.is_a?(SpBox)
#   y = y.val if y.is_a?(SpBox)
crystal build --release -o prog.bin prog.cr        # rc 0
./prog.bin > got2.out; diff -u <run>/ref.out got2.out
```

Result: **builds, and `diff` is EMPTY** — byte-identical to CRuby
(`/tmp/exp/n63/sym.out` from the adoption turn reproduced this; reproduced again
here at `/tmp/opencode/n64/{prog.cr,got2.out}` against run
`/tmp/opencode/n64/base/ref.out`).

Two things this rules out:

* an arm that fires only when BOTH sides are `SpBox` does not fix it (measured
  at iteration 63, re-confirmed by the shape of the divergence: one side is a
  box, the other the bare container);
* the element-wise `Array` compare is NOT missing — the iteration-62 note's
  diagnosis ("no element-wise Array compare") was wrong; what it never sees is
  the box.

## Experiment 2 — the emitter change, whole affected set

The change goes in ONE place: the top of the gated `sp_cmp_any` (gated by
`g->uses_cmp_any`), replacing the three pair-tests with two independent unwrap
lines per side.

* `JOBS=22 crystal_emission_manifest.sh generate` → **59 programs** change hash;
  emitted/refused unchanged at 2,408 / 6,751, so no program starts or stops
  being emitted.
* Subset = those 59 plus every program whose name contains `cmp`, `eq`, `eql`
  or `spaceship` (222 name matches) → 274 programs, run through
  `scripts/crystal_corpus.sh` with JOBS=22 and compared against
  `test/crystal_corpus_baseline.txt` row by row.

Result — **274 programs, exactly one status transition**, and it is the target:

```
BUILDFAIL -> BUILDFAIL   5
DIFF      -> DIFF        4
DIFF      -> PASS        1     test_poly_compare_recv_before_operand
PASS      -> PASS      124     (every baselined PASS in the set holds)
REFUSED   -> REFUSED   140
```

0 PASS regressions, 0 new DIFF, 0 new BUILDFAIL, and no program changed its
emitted/refused state (`emitted 2,408 / refused 6,751`, unchanged).

## Conclusion

The fix is one shared unwrap at the top of the comparator dispatch, not a new
arm. Sibling seams read the same `raw` without the `SpBox` hop — `sp_eql`,
`sp_ident`, the boxed `==` — and are the next item: this program's `Holder#eq`
line agrees today only because two unequal arrays are unequal either way, so a
`==` divergence there is latent, not absent.
