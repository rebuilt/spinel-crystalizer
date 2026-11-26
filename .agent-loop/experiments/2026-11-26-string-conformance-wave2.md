# 2026-11-26 (iteration 94) — `test/string_conformance_wave2.rb`: two build errors, both spelling gaps

## The row

BUILDFAIL in the adopted run `20261125-221854`, and re-measured live at HEAD
`2ffb23837` in the 92-row re-screen (`/tmp/screen`, 87 live build errors):
`crystal build` stops at

```
In …/test_string_conformance_wave2.cr:532:9
 532 | b = r.begin.as(Int); e = r.end.as(Int)
Error: can't cast Nil to Int
```

The build error is only that cast; the program's other half is a WRONG ANSWER
the cast hides from `crystal build`: Ruby's `String#split(pat) { }` **answers
the receiver** (probe: `x = "a-b"; y = x.split("-") { |p| p.upcase }; p y` →
`"a-b"`), while the emitter spelled `sp_ruby_split(…).each { … }` and Crystal's
`each` answers `Nil`, so the program's last two lines printed `nil`.

## Hypotheses

1. `SpStr`'s range store casts the bounds to `Int` unconditionally, so an
   open-ended range (`(2..)`) crashes the build. Reading the bound as
   `nil ? default` is the same rule `sp_mut_slice` already implements.
2. The block form is a value-position issue, not a dispatch issue: the subject
   must be bound in a temp and answered after the `.each`, exactly like the
   self-returning-iterator wrap of phase 483.

## Probe (CRuby 4.0.9, `test/../prog.rb`)

| subject | store | CRuby |
|---|---|---|
| `hello` | `s[2..] = "X"` | `heX` |
| `hello` | `s[2...3] = "X"` | `heX` |
| `hello` | `s[..1] = "X"` | `Xllo` |
| `hello` | `s[...2] = "X"` | `Xllo` |
| `hello` | `s[5..] = "X"` | `helloX` |
| `hello` | `s[9..] = "X"` | `RangeError: 9.. out of range` (this helper clamps; no corpus program reaches it) |
| `hello` | `s[-9..] = "X"` | `Xhello` |
| `hello` | `s[3..1] = "X"` | `helXlo` |
| `hello` | `s[1..-5] = "X"` | `hX` |
| `hello` | `s[4..] = ""` | `hell` |

Open-ended and beginningless ranges store Ruby's way (`..1` covers index 1);
an end-less range excludes nothing, so `2...` is treated as `2..` because
Crystal's exclusive endless range read answers `nil` past the end (`e < 0`
then erases to the end, which is Ruby's answer for `2...` on `hello` = `heX`).
`b > e` inserts at `b` — the existing behaviour, kept.

## Measurement

`bin/spinel --target crystal test/string_conformance_wave2.rb -S`, then hand-patch:

- `/tmp/exp/scw/a.cr` — runtime piece only: builds, but **2 of the 11 lines
  are wrong** (`nil` where CRuby answers `hello`), so piece 1 alone is not
  enough.
- `/tmp/exp/scw/b.cr` — both pieces: `diff -u ref.out got2.out` **empty**, all
  11 lines byte-identical to CRuby (`"h3??o"`, `"HEllo"`, `"heLLO!"`,
  `"ABllo"`, `"Qllo"`, `"hello"`, `["a", "b", "c"]`, `"a-b-c"`, …).

## Conclusion — both pieces land

Piece 1 is in the unconditional `CR_RUNTIME` prelude, so the manifest
re-emits every one of the 2,423 emitted programs and the next FULL run must
re-baseline (the same situation as iterations 577 / 866 / 886).

The emitter's block arm becomes (src/codegen_crystal.c, the `split` special
arm; the original lines `emit_indent(g); fputs(a_block >= 0 ? "p((" : "p(", …)`
and `… cr_emit_block(g, a_block); … emit_indent(g); fputs(")", g->out);`):

```c
char sp_sub_tn[32];
if (a_block >= 0) {
    snprintf(sp_sub_tn, sizeof sp_sub_tn, "__spsb%d", g->temp_counter++);
    emit_indent(g);
    fprintf(g->out, "%s = ", sp_sub_tn);
    cr_emit_str_subject(g, recv);
    fputc('\n', g->out);
}
emit_indent(g);
fputs(a_block >= 0 ? "p((" : "p(", g->out);
…
fputs("sp_ruby_split(", g->out);
if (a_block >= 0) fputs(sp_sub_tn, g->out); else cr_emit_str_subject(g, recv);
…
if (a_block >= 0) { … cr_emit_block(g, a_block); …
    fputc('\n', g->out); emit_indent(g);
    fputs(sp_sub_tn, g->out); fputs(")", g->out); }
```

and the runtime's `SpStr#[]=(r : Range, v)` starts with

```crystal
b = r.begin.nil? ? 0 : r.begin.as(Int)
e = r.end.nil? ? s.size : r.end.as(Int)
return s.replace(v) if b == 0 && e == s.size
return s.insert(b, v) if b > e
```

Verified at HEAD: `test_string_conformance_wave2` **BUILDFAIL→PASS** through
the corpus harness (byte-identical stdout and exit status), and a 421-program
subset (every test mentioning `.split`, a `..` range, or `SpStr`/scan/grapheme)
reports 112 PASS / 6 BUILDFAIL / 303 REFUSED with **0 PASS regressions** and
exactly one other move — `test_rescue_modifier_empty_container`
BUILDFAIL→PASS, which was already PASS in the live re-screen at HEAD (one of
its five), so it is not this rung's. The prelude change re-emits every program,
so the manifest is the authoritative sibling measurement: the emitted/refused
NAME SET is identical (2,423 emitted / 6,736 refused), only the 2,423 hashes
moved.

## Recorded for a later rung (measured, NOT landed)

- `sp_regex_split` and every `split` union-`case` arm **drop the block
  entirely** (a latent divergence, unchanged by this rung): no corpus program
  combines a block with a Regexp separator or a union subject.
- `Range#bsearch` on a non-numeric range must raise
  `TypeError: can't do binary search for String` (a beginless range names
  `NilClass`); the emitter has the numeric arms only
  (`cr_emit_expr`: the `bsearch` sites). `test/string_range_overlap_bsearch`
  needs that PLUS the union dispatch, so it stays BUILDFAIL.
- The block-with-`break` form keeps the old spelling on purpose (Ruby answers
  the break value there): `cr_node_has_kind(g->nt, block, NK_BreakNode, 0)`.
- `SpStr`'s other three `[]=` forms (index / index,count / regexp) still
  assume `e` is an `Int` and would take a nil-bound range at run time; not
  reachable from the corpus today.

## Tree-loss note

This turn hit the recurrence the driver named for iterations 92 and 93: the
working tree was restored to HEAD mid-turn (after `make`, the corpus subset
run, the manifest regeneration and a green gate — `git status` clean, both
edits and the note gone, no `git` command of mine). Re-applied from this note;
record the note before, not after, the edits.
