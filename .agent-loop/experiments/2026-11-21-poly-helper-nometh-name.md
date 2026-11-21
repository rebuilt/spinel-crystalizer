# 2026-11-21 — phase n21: the poly helpers' catch-all names its receiver (landed, 0 PASS)

Item (`STATE.md` `## NEXT` frontier (1), the census n20 measured and did not
land): the catch-all arms INSIDE the poly/union dispatch helpers
(`sp_step*`, `sp_chars_any`, `sp_each_*`, `sp_codepoints`, `sp_lines_any`,
`sp_count0`, `sp_sum*`, `sp_zip_any`, `sp_mul_any`, `sp_io_*_any`,
`sp_time_*_any`, `sp_getbyte`, `sp_send_any`) raise a `NoMethodError` built with
`#{x.class}`, which renders Crystal's `Float64` / `Int64` / `TrueClass` /
`Regex::MatchData` where CRuby prints the RECEIVER BY VALUE. n20 recorded the
repair as "a whole-corpus re-emission turn" and left it, with the cheap start:
"count which of those helper strings sit inside an `if (g.uses_*)` block before
editing."

## Hypothesis

H1: several of the 33 sites sit in the unconditional prelude, so fixing them
re-emits every program.
H2 (the cheap start): most sit inside a `g.uses_*`-gated block, so the delta is
only the programs that actually emit that helper.

## Commands and result

```sh
grep -c '#{[a-z_]*\.class}' src/codegen_crystal.c            # 33 sites
# for each site: is the enclosing emitted block inside `if (g.uses_...)`?
awk '/if \(g\.uses_/{gate=$0} /\#\{[a-z_]*\.class\}/{print NR, gate}' ...
```

H2 wins, cleanly: EVERY one of the 33 `NoMethodError` sites is inside a gated
prelude block. The unconditional prelude carries only `TypeError` texts (see
Residuals). Measured before editing, so the turn was scoped as a gated step and
it is: the manifest delta is **175 programs of 9,159**, not 2,308.

```sh
bash scripts/crystal_emission_manifest.sh generate
git diff --numstat test/crystal_emission_manifest.txt      # 175 / 175
```

The three probes (`/tmp/exp/n21/{five,six,eight}.rb`: `chars`, `codepoints`,
`sum`, `count`, `size`, `zip`, `getbyte` on a `Float` / `Integer` / `Symbol` /
`true` member of a mixed literal) print CRuby's exact text after the change:

```
undefined method 'chars' for an instance of Float
undefined method 'count' for true
undefined method 'sum' for an instance of Integer
```

and differed before (`Float64`, `TrueClass`, `Integer` without "an instance of").

## Landed form

All 33 arms now spell `#{sp_nmethod_recv_name(x)}` — n20's gated helper — and
the block that emits the text DECLARES the dependency by asking for the
definition at its own position, rather than the emitter carrying a companion
assignment per site (one place per decision):

```c
static void cr_prelude_recv_name_def(CrGen *g, Buf *b) {
  if (g->recv_name_emitted) return;   /* the helper travels with its FIRST user */
  g->recv_name_emitted = 1;
  buf_puts(b, CR_RECV_NAME_DEF);
}

static void cr_prelude_puts_recv_name(CrGen *g, Buf *b, int on,
                                      const char *text) {
  if (!on) return;
  cr_prelude_recv_name_def(g, b);
  buf_puts(b, text);
}
```

20 call sites go through it; 3 sites build their text with `buf_printf` (the
`'#{name}'` shapes) and set `g.uses_nmethod_recv_name = 1;` in the block.
Three literal misspellings in the same family were fixed on the way, found by
reading the arms rather than the probes: `sp_len_any`'s Int arm said `Int64` and
its MatchData arm said `Regex::MatchData`, and `sp_count0`'s Bool arm said
`TrueClass`.

**Two ordering bugs, both measured, both caught by the subset.** The first
version kept n20's emission point for the def (`if (g.uses_nmethod_recv_name)`
at one fixed place in the prelude) and only set the flag at each site. That is
wrong because `cr_prelude_puts_recv_name` runs LATE in `cr_emit_prelude`, after
several gated blocks: `test_boxed_time_round_ctime`, `test_io_puts_print_binary`
and `test_string_append_boxed_integer` went PASS→BUILDFAIL with
`undefined method 'sp_nmethod_recv_name' for top-level`. Lazy emission — the
first user writes the def — fixes it for both orders.
The backstop for a program that only asks for the helper while BODIES are
emitted, a trailing `cr_prelude_recv_name_def(&g, &b)`, must itself be gated on
`g.uses_nmethod_recv_name`: ungated it wrote the def into EVERY emitted program
and the manifest delta came out 2,304 rows instead of 175.

## Validation

The 175 changed keys, run twice through the corpus harness (16 jobs) — once with
the HEAD binary, once with the new one:

```sh
cp bin/spinel /tmp/exp/n23/spinel.new          # then build HEAD's source into bin/spinel
bash scripts/crystal_corpus.sh /tmp/exp/n23/subset.txt /tmp/exp/n23/subhead 16
bash scripts/crystal_corpus.sh /tmp/exp/n23/subset.txt /tmp/exp/n23/subfinal 8
```

Both runs: **158 PASS / 16 BUILDFAIL / 1 DIFF**, and a row-by-row `join` of the
two `results.txt` files reports NO move — 0 PASS regressions, 0 new DIFF, 0
status changes. (The committed baseline puts these 175 keys at 154 PASS / 16
BUILDFAIL / 4 REFUSED / 1 DIFF: four of them are n7–n19 gains not yet adopted.)
The manifest delta keys and the subset keys are the same 175 programs — checked
with `comm` against `git diff` of the manifest — so the subset covers exactly
what changed.

Two harness traps, both measured: copying the binary out of `bin/` does not work
— `SPINEL=/tmp/…/spinel` reports `builtins/enumerable.rb not found beside the
compiler` and every program comes out REFUSED — so the HEAD reference means
swapping `bin/spinel` itself; and a `cp` into `bin/spinel` while the compiler is
still running fails with `Text file busy`, silently leaving the OLD binary in
place for the next run (a concurrent `make` then turned the whole subset into
REFUSED). Build, then run; never overlap.

`bash scripts/crystal_agent_gate.sh` GREEN: agree=129 refuse=16 diverge=0,
manifest 2,308 emitted / 9,159, inventory clean at 34 rows.

No PASS is expected and none moved: the receivers these arms print are reached
only by programs that then fail at a later, unrelated seam (the 16 BUILDFAILs).
Like n19 and n20, this is a latent-divergence step.

## Residuals (measured, NOT landed)

- The `TypeError` texts (`sp_sum_any`, `sp_mul_any`, …) still interpolate
  `#{v.class}` for the ARGUMENT. They are wrong the same way, but the helper
  that renders a VALUE's class in a TypeError is `sp_ruby_class_name`, and that
  one is emitted UNGATED — switching them is the whole-corpus re-emission n21
  avoided. It needs its own gate first.
- `sp_ruby_class_name` has no `SpStr` arm, so a mutable String prints
  `SpStr` rather than `String` (a separate, small fix with the same cost).
- A nil member's `.chars` reaches Crystal's `NilAssertionError`, not Ruby's
  `undefined method 'chars' for nil`: the nil-receiver assert, not the message.
