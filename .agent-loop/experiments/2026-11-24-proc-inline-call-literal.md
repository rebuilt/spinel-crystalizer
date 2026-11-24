# 2026-11-24 — the proc/lambda gate: which shape is a rung? (phase n79)

## Item

Re-census the refused proc/lambda programs by OFFENDING SHAPE (not by the
bucket name `a lambda/proc`), pick the shape with the best (expected PASS) /
(risk + effort), and land it with its own gate.

## Census

Fresh full-corpus WHYS run (repo root, relative paths matter):

```sh
bash scripts/crystal_corpus_list.sh > /tmp/exp/n80/corpus.txt
while read -r p; do SPINEL_CRYSTAL_WHYS=1 bin/spinel --target crystal "$p" -S \
  >"/tmp/exp/n80/logs/$(basename "$p").whys" 2>&1; done < /tmp/exp/n80/corpus.txt
```

9,159 logs, 6,800 refused, 2,151 sole-obstacle rows (`/tmp/exp/n80/sole.tsv`).
The proc bucket is 128 sole-obstacle programs (`/tmp/exp/n80/pl.txt`), spread
over three obstacle texts: `a lambda/proc` (82), `method 'proc' is not in the
Crystal subset` (38), `method 'lambda' …` (8).

To name the offending shape the bucket log cannot, a TEMPORARY census was put
inside `cr_scan_proc_literals` (deleted before commit), printed under
`SPINEL_PROC_TRACE=1` for every literal in the 682 proc-mentioning programs:
the gate stage that refused it (`lit` / `nobinding` / `params` / `mutates` /
`uses`) and, for `uses`, the method each read of the bound local sits under
(`read-call=NAME`, `read-parent=KIND`).  Full trace:
`/tmp/exp/n80/trace.txt`.

Site counts: `nobinding` 1497, `params` 485, `lit` 239, `claimed` 222,
`mutates` 38. Read-call names: `call` 319, `===` 12, `parameters` 11,
`curry` 9, `to_proc` 8, `>>` 7, `arity` 6.

## Shapes rejected as this rung (measured, not assumed)

* `.curry` (9 sites, 12 sole programs) — dynamic saturation, `.class`, `>>`/`<<`
  composition: the parked Proc VALUE model.
* a proc inside an array/hash literal (`read-parent=ArrayNode` / `AssocNode`,
  16–21 programs) and a proc passed as an argument (`parent=ArgumentsNode`, ~6):
  the value itself must survive, same parked rung.
* non-local jumps in the body (`stage=lit`, ~8) — Crystal has no Proc-literal
  form for `return`/`break`/`yield`.
* a BOUND local whose `.call` sites disagree (`rescue_binding_captured_local`,
  `int_unbox_nil_ops`, `int_unbox_nil_sentinel`,
  `poly_receiver_cmethod_arity_unbound`, `string_handle_nil_local_tap`,
  `inlined_param_cell_binding`, `yield_method_printer_beside_appender`): the
  trace shows every read IS a `.call`, so `cr_proc_local_uses_ok` fails on its
  "exactly one write" or "every site passes the literal's own arity" arm. Those
  are Ruby's real Proc-value shapes (the name holds different Procs, or one Proc
  is called at two arities) and stay refused.
* `string_hash_literal_captured`, `string_yield_captured_param`
  (`-> { q << "!" }` over a captured String): `cr_proc_body_mutates_outer`
  refuses because the captured cell is a mutable String — the shared-handle
  rung, correctly untouched.

## The rung that paid

`stage=nobinding parent=CallNode call=call`: a proc/lambda literal with NO
local binding, called where it stands — `->(x) { x * 2 }.call(21)`,
`proc { … }.()`.  Ruby builds the Proc and calls it in one step, so the `.call`
written on the literal is the only site its parameters are ever bound from.
That makes every question the binding path asks of a local's *reads* answerable
of that single node, and no Proc VALUE needs to exist.

Two pieces, both inside the existing gate:

1. `cr_scan_proc_literals` gained the binding-less arm: no write node for the
   block, the literal's parent is a `call` CallNode whose receiver is the
   literal (no block, no safe-nav, not inside the block itself), the call passes
   the literal's own arity, no argument hands the mutable String handle
   (`cr_proc_arg_hands_handle`), and the body mutates nothing it captures
   (`cr_proc_body_mutates_outer`).  Anything else keeps the named refusal.
2. `cr_proc_param_spell` spells an analyzer-untied parameter for `wid < 0` from
   that one `.call` site's argument type, and `cr_proc_params` no longer
   requires `wid >= 0` to ask it (it returned 0 before, so the pin could never
   reach an untied parameter of an inline literal).

## Measurement

`crystal_emission_manifest.sh generate`: 2,359 → **2,363 emitted / 6,796
refused**, and the manifest delta is EXACTLY four programs:

| program | before | after |
|---|---|---|
| `test_index_opassign_value_prelude_rhs` | REFUSED | **PASS** |
| `test_lambda_nested_emit` | REFUSED | **PASS** |
| `test_proc_float_return` | REFUSED | **PASS** |
| `test_rescue_bind_in_lambda_proc_body` | REFUSED | **PASS** |

`bash scripts/crystal_corpus.sh` over those four: **4 PASS**, byte-identical to
CRuby with matching exit status.  Because every other program's emitted Crystal
hash is unchanged in the manifest, no baselined PASS can move — the delta is
the whole blast radius.  (The 11-program candidate list built from
`sole.tsv` ∩ inline-shape is a superset: seven of its members are the
`mutates` / multi-write / other-obstacle programs named above, which is why
only one of them appears here.)

## Conclusion

One more proc-literal shape is Ruby-faithful: the immediate call.  The bucket's
rest is the parked Proc VALUE model — `.curry`, composition, `parameters`,
`.class`, a Proc in a container or an argument position — plus the
shared-handle rung for a captured mutable String, and the multi-write /
multi-arity binding shapes.  A future rung may relax `cr_proc_local_uses_ok` to
a local written more than once when each write is claimed and each `.call` site
matches ITS OWN literal's arity; that is a different, larger gate than this one.
