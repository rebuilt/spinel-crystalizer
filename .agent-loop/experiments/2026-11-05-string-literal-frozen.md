# `"lit".frozen?` answers from the literal's own frozen flag (corpus-neutral, probe-verified)

Date: 2026-11-05 (iteration 685)
Item: the per-name refusal `frozen?` (46 programs), taken at the one shape whose
answer is exact.

## Finding

The static `frozen?` arm (iteration 480) answers `true` for the immediate kinds
and `false` for every other kind once the program contains no `freeze` call — and
deliberately EXCLUDES a String receiver because "Spinel's own model shares and
freezes string literals, while CRuby does not freeze a literal unless the file
carries `# frozen_string_literal: true`, which the emitter cannot see".

The emitter CAN see it: Prism records the pragma per literal in the node's `fzl`
flag (`spinel_parse.c` carries the per-line table), so a String LITERAL's
`frozen?` is exact.

## Change

The `frozen?` arm answers `true`/`false` from `nt_int(g->nt, recv, "fzl", 0)` for
a receiver that is a `NK_StringNode`, still gated on the program having no
`freeze` call. Any other String value (a computed string, a `dup`, an `SpStr`)
keeps the refusal, since its frozen-ness is unbounded.

Probe: `p "abc".frozen?` emits `false` (true under the pragma); the computed
`("a" + "b").frozen?` keeps its named refusal, as designed.

## Validation

* Manifest delta: **zero programs** — no corpus program calls `frozen?` on a
  direct String literal (they use locals/arguments). Kept because the answer is
  exact and the arm already exists; documented as corpus-neutral.
* Gate green (`JOBS=12`; manifest PASS, inventory PASS at 32 rows, ledger
  agree=107 refuse=19 diverge=2).

Counts unchanged: **PASS 1,588 expected / DIFF 32 / BUILDFAIL 272 / REFUSED
7,265**.
