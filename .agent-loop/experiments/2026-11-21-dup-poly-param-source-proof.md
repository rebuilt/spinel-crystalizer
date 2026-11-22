# 2026-11-21 (iter 28) — `dup` into the mutable buffer: a poly parameter needs a source proof

Taken as the turn's item (3) — a measured latent divergence — after item (1a) was
recorded (`2026-11-21-index-read-on-int64-cluster.md`), whose second seam named
it: the emitter's `dup`/`clone` arm binds `SpStr.new((recv).to_s)` for a receiver
the analyzer leaves POLY, with no proof that the value is a String.

## The divergence (no build error, so no corpus signal)

    def store(src)
      copy = src.dup
      copy[0] = "v"
      copy
    end
    p store([])
    p store(["a", "b"])

Emitted `copy = SpStr.new((src).to_s)`; `unsupported=0`, the program builds and
runs. CRuby answers `["v"]` and `["v", "b"]`; the binary answered `"v]"` and
`"v\"a\", \"b\"]"` — Ruby's `Array#dup` is an Array copy, and the arm rendered the
array's `to_s` into a String buffer.

## Hypotheses and probes

H1 — the poly-parameter disjunct is simply wrong: delete it. Result (built
against HEAD): `test_dup_untyped_index_write_shape` BUILDFAIL→REFUSED (good), but
`test_issue_3172` — a baselined **PASS** whose `g(word)` has a poly parameter and
whose copy is mutated with `c[i] = "z"` — goes PASS→BUILDFAIL
(`undefined method '[]=' for String`): Crystal's `String#dup` answers an immutable
String, so for the genuinely-String sources the buffer IS needed. Rejected.

H2 — keep the arm, but require that no value reaching the parameter is a value the
emitter knows is not a String. `cr_param_nonstring_source` walks every call node,
resolves its callee scope (`cr_callee_scope`, then `cr_constructor_scope` — the
same walk `cr_spstr_param_prune` uses), and treats as a counter-example an omitted
argument (the slot takes its default, nil) and every definite non-String kind. A
poly/unknown argument that is a read of ANOTHER method's parameter is followed into
that method's own call sites (depth cap 4, which answers a cycle: a path that
stops is "no proof", so the check stays conservative in the accepted direction).
`cr_poly_param_string_sources` is that test for the receiver's own scope.

Result: `store(src)` refuses (a `[]`/`["a","b"]` call site is a counter-example)
with the pre-existing named reason *a call on a polymorphic parameter (Crystal
specializes the parameter per call site, so the boxed dispatch seam cannot take
it)*; the `test_issue_3172` shapes — `f("hot".dup)` and the forwarded
`g([start].last)`, which the analyzer lowers to `g(start)` where `start`'s own
method is never called — stay accepted.

## Measurement

- Emission manifest over all 9,159 programs: **exactly one row changes**,
  `test_dup_untyped_index_write_shape` disappears (BUILDFAIL 93 → REFUSED, an
  honest refusal at the program's real seam, whose own header comment already
  describes the guess-the-shape bug, #3952). `test_issue_3172`'s hash is
  byte-identical to the adopted manifest (`bd428934…`), so its PASS is untouched.
- Corpus harness, the two programs: `test_dup_untyped_index_write_shape` REFUSED,
  `test_issue_3172` PASS. Since the delta verdict's cache key is the emitted `.cr`
  hash plus the test source, the unchanged manifest proves no other program's
  verdict can move.
- Ledger: two new cases — `expect_agree dup_poly_param_all_string_sources` (the
  accepted shape, byte-identical to CRuby: `"zot"`, `"zce"`) and `expect_refuse
  "a call on a polymorphic parameter"` for the array-source shape, so the lie
  cannot come back silently. agree 129 → 130, refuse 16 → 17.
- `bash scripts/crystal_agent_gate.sh`: **green**.

## Conclusion

A POLY receiver takes the mutable-`dup` arm only with a proof about where its
values come from. Expected counts: **PASS 2,181 unchanged / DIFF 34 / EXITDIFF 2 /
BUILDFAIL 92 / REFUSED 6,850**. Related but untouched: the same `.to_s`-on-poly
reasoning in the `||`-default arm (`cr_dup_or_stringish`) is a real guarantee —
Crystal's `||` drops the Nil arm, so one side being a String makes the value one.
