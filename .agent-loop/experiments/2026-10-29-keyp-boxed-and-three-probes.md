# `Hash#key?` on a boxed value: a refusal (and three probes that did not land)

Date: 2026-10-29 (iteration 247)
Frontier item: the poly-global truthiness thread recorded at 245, then the
`key?`/`size` build-fail clusters when the first proved larger than one rung.

## Probe 1 — poly global truthiness (not landed)

The plan was: rename the `$DEBUG` accessor to `g_DEBUG` (a helper used by the
definition and every read/write) and make a condition over a poly global ask the
box (`SpGlob.g_DEBUG.truthy?`) instead of Crystal's own truthiness. The accessor
rename works (the program builds), and `cr_emit_cond` was extended with
`cr_cond_boxed` (boxed local or poly global) plus an `&&`/`||` recursion.

It still printed `"bt"` where Ruby prints `"plain"`. Instrumentation showed why:
the condition path reaches `cr_emit_cond`, and the global is matched, but
`g->glob_types[i]` is **TY_NIL** — `$DEBUG` is only ever read here and the
analyzer types the read from the (absent) write, so the accessor is a concrete
`Nil?` slot, not the poly `SpValue` the first probe assumed. The truthiness of a
concrete `Nil?` slot is Crystal's own, so nothing fires. Making this rung work
needs the global's slot type to come from its uses (a small analysis question),
not from the read node. Reverted; the `$DEBUG` program stays refused
(iteration 245's uppercase-global rule).

## Probe 2 — `size`/`length` on a boxed value (not landed)

A refusal keyed on `cr_node_is_spvalue(recv)` refused **13 baselined PASSes**
(boxed containers whose `.size` is legal in Crystal). Reverted. The two
`undefined method 'size' for Int64` programs need the box's static type, not the
boxed flag.

## Probe 3 — `Array#eql?` after the sp_eql arm (no effect)

Placed behind the `sp_eql` arm so a claiming arm wins; the two build-failing
`Array#eql?` programs turn out not to reach that point at all (their receiver is
not an Array to the analyzer). No manifest change; reverted.

## Landed — `Hash#key?` on a boxed value

`g = options[group]; g.key?(key)` — a hash read out of a nested literal — emits
`g.key?`, and Crystal spells only `has_key?`; the dispatch seam has no `key?`
arm, so the program shipped a build error. `key?` on a boxed receiver (and not a
user method) is now a named refusal; a typed, unboxed hash still takes the
existing `key?` → `has_key?` remap.

Manifest delta is exactly one program, baselined BUILDFAIL:
`test_empty_hash_param_default` → REFUSED. 0 PASS lost, no new DIFF. (The two
`undefined method 'key?' for Hash(…)` programs do not take this path — they are
receiver-typed hashes whose call resolves elsewhere — and are still build
errors.)

Expected at HEAD: **PASS 1,114**, DIFF 70, BUILDFAIL 323, REFUSED 6,430.
