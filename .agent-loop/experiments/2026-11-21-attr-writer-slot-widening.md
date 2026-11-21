# 2026-11-21 (iteration 22) — the attr-writer slot: a generated `a=` takes the shared handle

## The question

`## NEXT` item (1) is the attr-writer / ivar `String | SpStr` widening family,
naming `test_share_stub_raise_target_handle` and
`test_attr_assign_value_overridden_writer`, with n742's warning that the
base/override form crashed when only one side widened. Which member needs what,
and does the widening have to touch the writer's parameter at all?

## Method: the cheap triage, then hand-patches

Re-ran the triage over all 104 baseline BUILDFAIL programs at HEAD `934a976e6`
(emit, `crystal build --no-codegen`, record the first error — 8 jobs, ~4 min):
99 ERROR, 3 BUILDS (n23–n25 already fixed them), 2 EMITFAIL. Fourteen first
errors name `SpStr`; four are the setter/constructor family:

| program | first Crystal error | verdict |
|---|---|---|
| `attr_assign_value_overridden_writer` | `Base#a=` given `SpStr` | **closable** |
| `attr_assign_value_arg_mutates` | `K#a=` given `SpStr` | **closable** (n26's `+` seam already landed) |
| `share_stub_raise_target_handle` | `Widget#code=` given `SpStr` | two seams: the setter chain, then the boxed slot |
| `string_ivar_sequence_value` | `@r` of `H` must be `(SpStr \| String)`, not Nil | three seams (nilable slot, Struct/Data ctor nil) |
| `string_handle_initialize_arms` | `K0.new` given `SpStr` | constructor parameter, unrelated to the writer |

Hand-patch, `crystal build --release`, run, diff against the pinned `.expected`:

1. `attr_assign_value_overridden_writer`, BOTH pieces (slot `@a : String | SpStr?`
   and `def a=(v : String | SpStr)`) → byte-identical (`true`, `"s"`).
2. The same program with the SLOT ONLY → byte-identical. Same for
   `attr_assign_value_arg_mutates` (`"s3s3"`, `"s3"`, `"s3"`, `1`).

   **The writer annotation is not needed.** The generated writer's body is the
   single assignment `@a = v`, and Crystal reads the parameter's type off the
   ivar declaration — the original error text `(String | Nil)` is exactly that
   inference. So the whole rung is one marking: the SLOT. That also answers
   n742's crash for this shape: widening the slot and the parameter are the same
   act here, so there is no half-open form to build.
3. `share_stub_raise_target_handle` with `def code=(v : String | SpStr)` in
   Gadget AND Widget (the `code` half, both classes as the handoff requires) →
   builds, and differs in ONE line: `p w.label` prints `"t"` where CRuby prints
   `"t?"`. The `label` half does not go through the ivar at all: the analyzer
   types `@label` poly, so the emitter declares `@label : SpValue?`, boxes the
   writer's value (`@label = sp_box(v)`) and answers the reader as `SpValue?`,
   and the emitted `sp_mut_shovel(sp_nil_recv(w.label(), "<<"), "?")` lands in
   the untyped fallback

   ```crystal
   def sp_mut_shovel(x, y) : SpStr?
     x.is_a?(SpStr) ? (x << y) : nil   # an SpValue answers nil: no mutation
   end
   ```

   i.e. the boxed-slot identity model, one of the parked rungs. The program is
   NOT closable by this rung; leaving the setter chain un-widened keeps it an
   honest BUILDFAIL instead of a DIFF.
4. `string_ivar_sequence_value` with the slot nilable → the next error is
   `S.new` given `Nil` for a `String | SpStr` Struct member, so it needs the
   nilable-member/ctor-default rung as well. Not this item.

## Conclusion

Mark `c<owner>@<name>` in `spstr_ivars` when a call site assigns a shared
mutable String to a setter the receiver's class chain GENERATES (a program-
written `def name=` is a def scope the call-site loop already marks, and a chain
whose first answer is such a definition is left to the virtual-dispatch rung).
One mark widens the declaration, and Crystal infers the writer's parameter from
it; `cr_ivar_is_spstr` then makes the reader's answer the union everywhere the
emitter already asks that question.

Measured result: the emission manifest changes for EXACTLY the two
`attr_assign_value_*` programs (2 rows, hash changes only, totals unchanged at
2,310 emitted / 6,849 refused), and both go BUILDFAIL→PASS through the corpus
harness. `cr_scan_ivar_written_spstr` gained the same `spstr_ivars` check so a
marked slot reads as the handle; it is corpus-neutral (the set is empty while
the scan itself runs, and every other mark source already answers through a
write node).
