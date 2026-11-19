# 2026-11-19 (iter 45) — respond_to? on a rescued exception: per runtime class

Target: `test/respond_to_exception_own_class` (the respond_to? family's last
measured singleton). CRuby 4.0.9's answer:

```
[GadgetError, false]        # respond_to?(:label) is false for GadgetError
nil
[false, false, true, true]  # label / hidden / hidden+include_all / message
[WidgetError, true]
"w"
[true, false, false, true]
[SubWidgetError, true]      # inherited from WidgetError
"w"
[true, false, false, true]
[RuntimeError, false]
nil
[false, false, false, true]
[ZeroDivisionError, false, true]
```

Refusal today (6 sites): `method 'respond_to?' is not available on this
receiver (Crystal's Object has no such method)` — the census arm stands down
for a `TY_EXCEPTION` receiver as soon as any program exception class answers the
name, and the named refusal is all that is left.

## What the analyzer and the emitter already do (probes, no source change)

- `/tmp/exp/exc-respond/p1.rb` — a rescued `WidgetError`: CRuby answers
  `label=true, hidden=false, hidden+true=true, message=true, to_a=false,
  then=true`. Spinel already answers `message`/`to_a`/`then` statically, so the
  census maps `TY_EXCEPTION` correctly whenever no program class owns the name;
  only the class-owned names (`label`, `hidden`) refuse.
- `/tmp/exp/exc-respond/p3.rb` — a method PARAMETER called with a rescued
  exception is also typed `TY_EXCEPTION`, so an arm keyed on that type fires
  inside `def check(e)` as well as at the `rescue => e` site.
- `/tmp/exp/exc-respond/p2.cr` — the emitted shapes the arm has to live with:
  `class WidgetError < Exception`, `class SubWidgetError < WidgetError`,
  `class GadgetError < Exception`; the clause binds `rescue e__bp8 : Exception`
  in a block and `rescue e` at top level; `raise k, "x"` over a class value
  emits an `if __sprc1 == <Cls>` chain whose builtin arms build
  `SpClassName.new("RuntimeError")` — so a rescued builtin's runtime class is
  Crystal's `Exception` and lands in the dispatch's negative answer, which is
  CRuby's answer for `label`/`hidden` anyway.

## The decision

Answer per runtime class with the same per-class test iteration 793's
zero-argument user-method dispatch uses (`is_a?` over the emitted class names),
with `cr_respond_to_static(TY_EXCEPTION, …)` — Exception's own census — as the
base. Exception's surface is inherited by every exception class, so when the
base answers `true` every class does and the answer is static.

`is_a?` is the class test a `when` arm performs, so one `WidgetError` test
covers `SubWidgetError`; answering-ness is monotone up the superclass chain, so
the negative answer needs no further arms.

## The measured safety gates (each one measured, none assumed)

Every gate is applied ONLY on the new path (which today is a refusal), so no
baselined PASS can newly refuse:

- a program that defines `respond_to?`/`respond_to_missing?` — the existing
  stand-down (`cr_program_respond_override`);
- a receiver that may be nil or emits an `SpValue` (`cr_value_maybe_nil`,
  `cr_node_is_spvalue`, `cr_recv_boxed`): `nil.respond_to?` raises and a boxed
  value cannot answer `is_a?` for a program class;
- a name a PROGRAM MODULE defines while some exception class includes or
  prepends a module: `cr_class_answers_method` walks the superclass chain only,
  so an included module's method would answer false where Ruby answers true.
  Guarded by `cr_respond_exc_mod_risk` (module defines the name AND some
  exception class includes/prepends anything);
- a class that `undef`s the name, and an answering class with no emitted name:
  either would make the negative arm lie, so both keep the refusal;
- visibility: `comp_method_vis_in_chain` must be `SP_VIS_PUBLIC` unless the call
  passes a literal `true` for include_all. Without this the private `hidden`
  would answer true, which CRuby answers false.

## Result

Manifest delta is exactly one program (`test_respond_to_exception_own_class`,
`-` → its hash): no other program in the corpus reaches this path, so no
exposure and no regression surface. The emitted program builds and is
byte-identical to CRuby; a 67-program `*respond_to*` subset run reports the
target PASS and every other program at its committed verdict (the subset's other
REFUSED→PASS rows are iterations 41–44, still awaiting adoption).

Ledger: new `expect_agree "respond_to_exception_class"` case, verified
byte-identical by hand before the ledger was run.
