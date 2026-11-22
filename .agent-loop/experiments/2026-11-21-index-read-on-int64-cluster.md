# 2026-11-21 (iter 28) — the `undefined method '[]' for Int64` BUILDFAIL pair

Assigned as the turn's first candidate: the only BUILDFAIL cluster with more than
one member, on the theory (STATE `## NEXT` (1a)) that the failure is an index read
the emitter asserts non-nil and then indexes a second time, fixable with a
nil-tolerant inner read or the `sp_masgn_at` destructure.

## Cluster members

`bash scripts/crystal_buildfail_survey.sh .agent-loop/corpus/20261121-141553`
-> `undefined method '[]' for Int64`, 2 programs:
`test_dup_untyped_index_write_shape` and `test_local_read_before_widen`
(`grep -l` over the run's `logs/*.build` names both).

## Hypotheses and discriminating probes

H1 — `test_dup_untyped_index_write_shape` fails because the inner read asserts
non-nil; a nil-tolerant `[]?` (or the `sp_masgn_at` destructure) is enough.

H2 — it fails because the recursive call narrows the unannotated parameter.

Emitted shape (`bin/spinel --target crystal -S test/dup_untyped_index_write_shape.rb`):

    def build(node, n : Int64)
      copy = SpStr.new((node).to_s)
      sp_mut_aset(copy, 0_i64, if n.zero?()
      7_i64
    else
      build((node[0_i64]).not_nil!, n - 1_i64)
    end
    )
      copy
    end
    p(build(Array(SpValue).new, 0_i64))
    p(build([[1_i64]], 1_i64))

`node` carries NO annotation, so Crystal instantiates `build` per call signature
AND through the recursive call: `Array(SpValue)` from the first site,
`Array(Array(Int64))` from the second, then `node[0]` of that is `Array(Int64)`,
whose `node[0]` is `Int64` -> a third instantiation whose `node[0]` is
`Int64#[]`, which Crystal's Int does not define. That is the error:

    In a.cr:1773:14
     1773 | build((node[0_i64]).not_nil!, n - 1_i64)
     Error: undefined method '[]' for Int64

Probe A (H1): the same file with the inner read written nil-tolerantly,
`build((node[0_i64]?).not_nil!, n - 1_i64)` -> the FIRST error moves earlier, to
the first instantiation:

    Error: undefined method '[]?' for SpValue

i.e. the receiver of the very first instantiation is the BOXED carrier
(`Array(SpValue)`), and neither `[]` nor `[]?` exists on `SpValue`. A nil-tolerant
read therefore does not help at all; it only changes which instantiation reports
first. `sp_masgn_at` does not apply — there is no multi-assign in the program.

Probe B (H2): the narrowing is not about nil at all: the recursion keeps
re-instantiating the parameter with a smaller type, so ANY spelling of a dynamic
index read on it needs (i) a boxed/annotated parameter so the recursion stops,
and (ii) a runtime kind dispatch for `[]` (`Integer#[]` is bit access in Ruby,
`Array#[]`/`Hash#[]` are lookups).

## Conclusion

H1 is false. Both cluster members are the ALREADY-PARKED blocker
(BLOCKERS.md line 59, "a local read before the statement that widens its type",
which names both programs): the analyzer types the value POLY, the backend emits
it unannotated, and every method on it needs the per-member `case` dispatch of
the boxed-local / emitted-union-member model. Recording and moving on, as the
handoff's stop rule directs ("if the next error is another seam, record and move
on"). The probe adds the fact that the same shape appears through a *method
parameter* re-instantiated by recursion, not only through a widened local — a
boxed-parameter annotation is part of the unblock, not just a widened-local one.

Second seam, recorded too: `copy = node.dup` on a POLY receiver is emitted as
`SpStr.new((node).to_s)` — Ruby's `Array#dup`/`Hash#dup` answer the same kind, so
even with the build error fixed this program would print a String where CRuby
prints `["v"]` and `{0 => "v"}`. Only 6 emitted programs in the adopted run spell
`SpStr.new((`, so this is not a wide latent divergence today; it is the
mutable-String `dup` gate answering for a receiver it cannot prove is a String.
