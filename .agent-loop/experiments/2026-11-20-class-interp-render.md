# 2026-11-20 — n10: the `class` sole-obstacle bucket — the interpolation RENDER shape

Item (from `STATE.md` `## NEXT`): the 25 sole-obstacle programs whose reason is
`method 'class' is not in the Crystal subset`, with iteration 669's caveat — the
non-render `.class` family was measured dead there. The handoff's instruction was
to census the 25 by RECEIVER SHAPE and land only the shape the four landed rungs
(548 builtin-module, 622 method-tail, 758 fresh-literal cast, 790 `<=>`) do not
cover.

## Census

Unique dir `/tmp/opencode/i003-class` (NixOS: run workers as `bash one.sh`).

```sh
bash scripts/crystal_corpus_list.sh > list.txt
grep -l '\.class' $(cat list.txt) > cand.txt        # 1851 programs
cat cand.txt | xargs -P 24 -n1 bash one.sh           # ~13 s
# one.sh: SPINEL_CRYSTAL_WHYS=1 bin/spinel --target crystal $f -S, keeping the
# `spinel-crystal-why:` lines, `sort -u`
```

145 programs carry the `class` reason; for 25 of them the DEDUPED obstacle SET is
exactly that one reason. (The compiler's own "(N total outside the subset)" can be
>1 while the set is one line — five `class` sites collapse under `sort -u`.)
The offending line of each, taken from the plain refusal message
(`grep -m1 '^spinel:'`), splits them into four shapes:

| shape | programs | verdict |
|---|---|---|
| `"#{x.class}"` — string INTERPOLATION | 4 | **not covered by any landed rung** |
| `x.class.<cmeth>` — a class-method chain | 8 | parked class-VALUE model (743: a per-class metaclass if-chain regressed 7 PASSes) |
| `self.class.new(...)` — constructor through the class value | 2 | parked class-VALUE model (791 covers only `SpClassName#new(msg)`, exceptions) |
| class value in `==` / `case` / `p` / method tail | 11 | parked class-VALUE model (743, 790, 550) |

The interpolation shape is the one gap: `cr_emit_interp_parts`
(`src/codegen_crystal.c:16636`) already treats the interpolated expression as a
RENDER position for nil (`g->nil_ok = 1`) but never sets `ctx.class_render`, so
the `.class` arm (`src/codegen_crystal.c:38401`, `int render =
g->cur_ctx.class_render`) falls through to the allowlist refusal — while
`p x.class`, `x.class.to_s` and `.name`/`.inspect` all render through the
`SpClassName` shim. Ruby interpolates with `to_s`, so the interpolated `.class`
IS Ruby's class name.

## Experiment

One-line change: set `g->ctx.class_render = 1` around the single-expression
interpolation (save/restore, exactly as `cr_emit_call_inner`'s print arguments
do). The multi-statement path (`"#{a; b}"`) is left alone: `cr_emit_expr_raw`
clears the ambient flag for children, so a statement-list emission would mark the
FIRST statement, while the rendered value is the LAST — the bare spelling stays.

Probe `/tmp/opencode/i003-class/exp/interp.rb` (`"a #{self.class} b"`,
`"#{w.class}"`, `p "x#{1.class}y"`): emits `sp_class_of_exc(w)` inside the
interpolation; `crystal build` clean; output byte-identical to CRuby.

## Result — the shape lands, but only one program reaches PASS

`bash scripts/crystal_emission_manifest.sh generate` → manifest delta of exactly
**5 programs** out of 9,159 (2,294 → 2,297 emitted):

| program | before | after |
|---|---|---|
| `test_class_method_bare_new_builds_descendant` | REFUSED | **PASS** (`def to_s = "#{self.class}(#{@name})"`) |
| `test_object_reopen_implicit_self` | PASS | PASS (canary — emitted text changed) |
| `test_super_to_object_method` | PASS | PASS (canary — emitted text changed) |
| `test_unreferenced_class_beside_used_class` | REFUSED | BUILDFAIL — next seam: `Array(Int64)#[]?` with a `Child` argument |
| `test_user_eq_hash_operand` | REFUSED | BUILDFAIL — next seam: `Expect.new` wants `SpValue`, not `Hash(String, String)` |

`bash scripts/crystal_corpus.sh <5 programs> … 5` → 3 PASS / 2 BUILDFAIL, both
canaries held, 0 regressions. The two exposures are each a DIFFERENT unrelated
seam (one container-index, one boxed-store), so they are recorded debt, not a
half-landed rung.

## Conclusion

Landed: the interpolation render. **+1 PASS, 0 regressions, 2 REFUSED→BUILDFAIL
exposures**, manifest delta exactly 5 rows. The remaining 21 `class` programs are
all the parked class-VALUE model (chains `x.class.cmeth`, `self.class.new`, and a
class value in `==`/`case`), whose measurement is 743's; this rung does not move
them.
