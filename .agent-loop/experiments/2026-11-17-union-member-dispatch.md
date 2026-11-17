# Emitted-union member dispatch (iteration 8 of the 2026-11-17 run)

Item: the "emitted-union MEMBER LIST" rung — emit one run-time `case` arm per
union member with that member's own spelling of the method.

## Measurement 1: the `map`/`each` slice is corpus-dead

Hypothesis (from BLOCKERS 2026-11-02): `map`/`each` on a union receiver is the
largest slice, worth ~29 programs.

Command:

```sh
grep -lE "undefined method '(map|each)'" .agent-loop/corpus/20261117-083657/logs/*.build
grep -lE "no overload matches.*(map|each)"  .agent-loop/corpus/20261117-083657/logs/*.build
grep -lE '\]\[[0-9]\]\.(map|each|collect|flat_map|select|reject|sort_by|any\?|all\?)' test/*.rb
```

Result: **zero** build failures mention `map`/`each`, and the 11 programs with a
mixed-literal element read followed by an iterator contain **no** program that is
currently REFUSED or BUILDFAIL. The six programs the BLOCKERS row named
(`test_poly_walk_array_kinds`, `test_boxed_range_iterators`, `test_issue_2924`,
`test_boxed_split_regexp_limit`,
`test_poly_recv_string_shortcut_beside_class_method`) are all **PASS** now;
`test_cmp_two_elem_reads` is REFUSED for an unrelated comparator seam.

Conclusion: the `map`/`each` slice has no remaining PASS in the corpus, so it is
corpus-dead; building the general member-list engine for it buys nothing this
turn. Recorded so no later turn re-measures it.

## Measurement 2: a per-member `case` for a Hash replacement

The build-fail survey names `test_poly_gsub_str_str_hash` as
`undefined method 'gsub' for Int64 (compile-time type is (Int64 | String))`:
`s` is a poly parameter (`src.body` is String on `A`, Int on `B`), and
`ESCAPES` is a Hash replacement. Its only error is that one call.

Hand-patch: replace the emitted `s.gsub(PATTERN, ESCAPES)` with

```crystal
(__sp_ghu0 = s
__sp_ghp0 = PATTERN
__sp_ghh0 = ESCAPES
case __sp_ghu0
when String then sp_gsub_hash(__sp_ghu0, __sp_ghp0, __sp_ghh0, false)
when SpStr  then sp_gsub_hash(__sp_ghu0.to_s, __sp_ghp0, __sp_ghh0, false)
else raise(SpNamedError.new("NoMethodError", "undefined method 'gsub' for " + sp_ruby_class_name(__sp_ghu0)))
end)
```

Command: emit, build, `diff -u ref.out got.out` against CRuby 4.0.9.

Result: builds and is **byte-identical** to CRuby
(`a&amp;b&lt;c&gt;`).

Conclusion: the slice is safe and gains one PASS. The existing Ruby-faithful
`sp_gsub_hash` (key miss substitutes "", `SpLM` backref) is reused, so the
receiver's `case` needs only two value arms plus Ruby's NoMethodError.
Landed as an arm in `cr_emit_call_special`, gated on the receiver being
union/poly (not a definite String, which the typed arm already owns) with a
Hash/`HashNode` replacement and a Regexp/String pattern, and on
`!cr_any_method_named`.

Manifest delta: exactly **one** program (`test_poly_gsub_str_str_hash`), which is
the only corpus program whose emitted text changes — so 0 regressions is proven
by construction, and the 1-program corpus harness run reports PASS.
