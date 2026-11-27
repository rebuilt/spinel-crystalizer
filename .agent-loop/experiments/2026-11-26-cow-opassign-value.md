# n131 — the lowered `recv.attr op= v` answers Ruby's computed operand

Date: 2026-11-26 (iteration 105). HEAD at start: `36d1704ce` (n130).

## Why this item

The driver's handoff names it as the one measured-live rung: iteration 104's
`~` arm turned `test/call_op_write_def_writer_call_recv.rb` REFUSED→DIFF, and
the DIFF is NOT the `~` — it is one line:

```
$ diff expected got      # at HEAD 36d1704ce
-201
+73
```

Ruby 4.0.9 answers `x = (regs[1].value += 200)` as **201** (the COMPUTED operand)
while the store keeps what the writer stored (`201 & 0x7f` = 73). Crystal's
assignment expression answers what the *writer returns*, so the emitted program
prints 73.

## Hypothesis

`desugar_call_op_write` (src/analyze_desugar.c:8026) lowers
`recv.attr op= v` with a program-defined writer into

```
(__cow_N = recv; __cow_N.attr=(__cow_N.attr op v))
```

for a receiver that is not a pure read. That second statement IS a
`call_is_setter_assign` node (attr_write flag + a plain `name=` setter), so the
**existing** setter-value wrapper in `cr_emit_call_special` (src/codegen_crystal.c
:47427, "The same value rule when the argument is NOT a pure read") already knows
how to answer the argument:

```
(<bin>).tap { |__spset| <recv>.attr=(__spset) }
```

but it is gated on `g->cur_ctx.value`, and the paren's body is emitted through
`cr_emit_stmts` → `cr_emit_stmt`, whose default arm sets
`g->ctx.value = (id == g->tail_value || id == g->fold_tail) ? 1 : 0`
(src/codegen_crystal.c:51422). Inside a `( )` body no statement is a tail, so the
wrapper never fires — while the SIMPLE-receiver form (a local, self, an ivar, a
constant) is rewritten by the analyzer into a bare call and DOES reach it.

## Probe (CRuby 4.0.9 vs the emitted program, at HEAD)

`/tmp/opencode/e105/probe.rb` — three receiver shapes, each in value position:

```
a = (local.value += 200)     # simple receiver  -> emitted as (local.value() + 200_i64).tap { |__spset| local.value=(__spset) }
b = (h.reg.value += 300)     # call receiver    -> emitted as (__cow_26 = h.reg(); __cow_26.value=(__cow_26.value() + 300_i64))
c = (regs[0].value += 400)   # index receiver   -> same __cow_ shape
```

CRuby: `201 73 301 45 401 17 …`   Emitted: `201 73 45 45 17 17 …`

So the SIMPLE path is already right and only the `__cow_` lowering is wrong —
exactly the asymmetry the handoff predicted. The emitted `.cr` line for the
simple form is quoted above (probe.cr:1915); the cow form is probe.cr:1917-1922.

## Conclusion / design

The smallest correct change is EMITTER-only (the analyzer is reused untouched,
and the same lowered tree feeds the C backend, which is out of scope here):
recognize the lowered body at the `NK_ParenthesesNode` arm and emit its LAST
statement in value position, which is true anyway — the last statement of a
parenthesised expression IS its value — so the existing wrapper fires.

The shape is named (`__cow_` is a name only `desugar_call_op_write` builds;
`desugar_call_or_write_reopen` shares the prefix but its second statement is an
`||`, not a call, so it does not match) and structurally checked: two statements,
a `__cow_`-prefixed local write, then a one-argument attr-write call whose
receiver reads exactly that local.

Rejected: making the last statement of EVERY paren body a value position. It is
the same truth and would fix other latent cases, but it also switches on the
self-return-iterator and other value-only arms inside every parenthesised body —
a blast radius this loop cannot measure in one turn.

Note that the analyzer already TYPES the node as the argument
(`analyze_infer.c:3647`: `*out = call_is_setter_assign(nt, id) ?
infer_type(c, argv[0]) : TY_POLY`), so the emission and the analyzer type agree
after this change where before they disagreed.

## The change (exact text)

`src/codegen_crystal.c`, new helper immediately before `cr_emit_expr_raw`
(line 19465, after the `cr_emit_expr` wrapper above it):

```c
/* The analyzer lowers `recv.attr op= v`, with a program-defined writer, into
   (__cow_N = recv; __cow_N.attr=(__cow_N.attr op v)) -- desugar_call_op_write,
   which also binds the receiver so Ruby's single evaluation holds. The lowered
   store answers what the WRITER returns; Ruby's op-assign answers the COMPUTED
   operand (`regs[1].value += 200` stores 201 & 0x7f and answers 201), which is
   also the type the analyzer gives the node. Recognize that body so its last
   statement is emitted in VALUE position and the setter-value wrapper in
   cr_emit_call_special answers the argument. `__cow_` is a name only that
   lowering builds; the `||=` twin puts an `||` in this position, not a call. */
static int cr_cow_write_body(CrGen *g, int body, int *st0, int *st1) {
  if (body < 0 || nt_kind(g->nt, body) != NK_StatementsNode) return 0;
  int n = 0;
  const int *arr = nt_arr(g->nt, body, "body", &n);
  if (n != 2 || !arr) return 0;
  int w = arr[0], c = arr[1];
  if (nt_kind(g->nt, w) != NK_LocalVariableWriteNode) return 0;
  const char *wn = nt_str(g->nt, w, "name");
  if (!wn || strncmp(wn, "__cow_", 6) != 0) return 0;
  if (nt_kind(g->nt, c) != NK_CallNode || !nt_attr_write(g->nt, c)) return 0;
  if (nt_ref(g->nt, c, "block") >= 0) return 0;
  int argc = 0;
  if (!call_args(g->nt, c, &argc) || argc != 1) return 0;
  int recv = nt_ref(g->nt, c, "receiver");
  if (recv < 0 || nt_kind(g->nt, recv) != NK_LocalVariableReadNode) return 0;
  const char *rn = nt_str(g->nt, recv, "name");
  if (!rn || !sp_streq(rn, wn)) return 0;
  *st0 = w; *st1 = c;
  return 1;
}
```

`src/codegen_crystal.c`, the `case NK_ParenthesesNode:` arm (line 20779), old:

```c
      int peel = cr_tap_lowered_receiver(g, id, e);
      if (peel >= 0) e = peel;
      buf_puts(b, "(");
      if (e >= 0) cr_emit_expr(g, e, b); else cr_emit_stmts(g, body, b, 0);
      buf_puts(b, ")");
      return;
```

new:

```c
      int peel = cr_tap_lowered_receiver(g, id, e);
      if (peel >= 0) e = peel;
      int cw0 = -1, cw1 = -1, cown = (e < 0 && cr_cow_write_body(g, body, &cw0, &cw1));
      buf_puts(b, "(");
      if (cown) {
        /* The lowered `recv.attr op= v`: the last statement is the paren's
           value, and Ruby's op-assign answers the COMPUTED operand, so emit it
           in value position -- the setter-value wrapper then spells the store
           so it answers its argument. */
        cr_emit_stmt(g, cw0, b, 0);
        int pv = g->ctx.value;
        g->ctx.value = 1;
        cr_emit_expr(g, cw1, b);
        g->ctx.value = pv;
      } else if (e >= 0) {
        cr_emit_expr(g, e, b);
      } else {
        cr_emit_stmts(g, body, b, 0);
      }
      buf_puts(b, ")");
      return;
```

## Measurement plan

1. rebuild, re-run the probe (expect byte-identical to CRuby).
2. `scripts/crystal_emission_manifest.sh generate` — the delta names ONLY the
   programs with a lowered `recv.attr op=` (the cow shape); review it.
3. Re-run every program in the manifest delta through the corpus harness and
   require 0 PASS regressions; expect `test_call_op_write_def_writer_call_recv`
   DIFF→PASS.
4. Add a `crystal_difference_test.sh` `expect_agree` case for the target so the
   rule cannot regress silently.
5. Full `scripts/crystal_agent_gate.sh`.

## Result

LANDED. `cr_cow_write_body` + the `NK_ParenthesesNode` value-context arm
(`src/codegen_crystal.c`): the lowered body's last statement is emitted with
`ctx.value` set, so the existing setter-value wrapper fires and the
`op=`'s operand answer is what the expression answers. Emission delta is
EXACTLY the two `__cow_` programs in the corpus:

| program | before | after |
|---|---|---|
| `test_call_op_write_def_writer_call_recv` | DIFF | PASS (byte-identical to CRuby) |
| `test_attr_op_write_method_tail_branch` (baselined PASS) | PASS | PASS (re-ran, held) |

so HEAD reads PASS 2,306 / REFUSED 6,734 against the claimed run
`20261126-074627` (2,303). Manifest 2,425 emitted / 6,734 refused of 9,159.

The ledger gains `expect_agree "attr_op_write_answers_operand"`: the same three
receiver shapes with a writer that MASKS its argument (`@value = v & 0x7f`), so
the case proves the OPERAND VALUE is answered rather than an identity store --
`201 / 301 / 401 / 53` plus the `|=` line, agreed with CRuby before it was added.

Also measured, unchanged: the simple receiver form (a bare local, the first
probe line) already emitted `(local.value() + 200_i64).tap { … }` and answered
201 -- the bug was only ever the `__cow_`-lowered receiver.
