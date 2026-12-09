# 2026-12-09 — `rescue NoMethodError`: name the error, keep the clause refused (n317)

## Why this item

The driver's HANDOFF said "re-survey", so the frontier was rebuilt from the
emitter's own refusal log (`SPINEL_CRYSTAL_WHYS=1 bin/spinel --target crystal
prog.rb -S`, 9,159 programs, 6,258 REFUSED, 2,101 with exactly ONE obstacle).
The sole-obstacle histogram:

| sole obstacle | programs |
|---|---|
| instance variable with a polymorphic/unknown type | 173 |
| **exception class 'NoMethodError' has no Crystal equivalent to catch** | **111** |
| lambda / proc literal | 83 |
| pattern matching | 81 |
| integer value outside Crystal's Int64 | 67 |
| `<<` on an immutable String | 56 |
| 'TypeError' has no Crystal equivalent | 55 |
| keyword-argument hash | 44 |
| `proc` / `UnboundMethod` / `Fiber` / `Complex` | 34 / 20 / 19 / 28 |

563 programs carry the NoMethodError reason in total (a program can carry it at
several rescue sites — 942 reason lines). It beat the bigger buckets on
cost/benefit: the ivar and immutable-String-`<<` buckets are multi-rung
representation models whose last attempts (n311, n306, the frozen-container
widening) landed 0–2 PASS for exposures, while this one looked like a *name*.

## Experiment 1 — is the refusal conservative?

`test/rescue_no_method_error_typo.rb` (a Struct receiver, a missing method,
`rescue NoMethodError => e; puts e.message`). Hypothesis: the class exists in
the emitted program already, so the clause would just work.

Method: `cr_exc_declared_class` is what keeps the clause refused — it returns 1
for the classes the emitter *declares itself*, and its caller turns that into
"cannot map this operand" (the emitter's own comment: a builtin's raise "is not
Ruby's class at every site … so the clause would silently miss"). Dropping
NoMethodError from that list makes the program emit, build and print
CRuby's message.

Conclusion: the refusal is about the OTHER sites, not this one. The dispatch
seams raise Ruby's NoMethodError *text* under the Crystal class `ArgumentError`,
so a mapped clause misses in exactly the programs that need it.

## Experiment 2 — name the error (this is what landed)

18 sites carry the text `undefined method '<m>' for …`: 14 in
`src/crystal_runtime.h` (`sp_box_get`, `sp_box_set`, `sp_box_arity`,
`sp_box_send` + its 16 generated arities, `sp_box_respond_to`, the `super`
fallback, the call-value and reopen fallbacks) and 4 in the emitter. All 18 now
raise `NoMethodError`, and the prelude declares

    class NameError < Exception
    end
    class NoMethodError < NameError
    end

once, before the runtime block, with the three sites that previously declared the
classes piecemeal (the `rb_exc_*` block, the struct-member-miss block, the
`uses_*` block) deferring to it. `comp_class_index` suppresses the declaration
for a program that declares either name itself. Crystal has **no
`StandardError`** (probe: `Error: undefined constant StandardError`), which is
why the parent is `Exception`; `rescue StandardError` fidelity is unaffected
because the emitter's `sp_std_error?` allow-list does not name NoMethodError and
falls through to `true`.

Two `sp_box_send17` raises keep `ArgumentError`: their text is
"sp_box_send17: arity table mismatch", an emitter invariant, not Ruby's answer.

Because the runtime block is in every program, the declaration must be too — the
whole corpus re-emits (manifest: **2,901 rows rewritten, none added, none
removed**), which is what makes the next FULL run mandatory.

## Experiment 3 — cost of opening the clause, measured honestly

Emit-level A/B against a HEAD build (`bin/spinel.head`, built from a HEAD
worktree plus `local.mk`) over the 563 programs that carry the reason, comparing
the emitted byte count (a refusal emits zero bytes):

    checked=563   flipped REFUSED->emitted = 111   already-emitted shape change = 0

Then the corpus harness over those 111:

    15 PASS    21 DIFF    75 BUILDFAIL

The 21 DIFFs are not a raise-class problem — each is a body defect in a rung the
refusal used to hide. Reproduced by hand for `test_boxed_to_i_nomethod`:

    -5
    +undefined method 'to_i' for an instance of Time

i.e. `sp_to_i_any` has no `Time` arm, so the emitter's own fallback raises where
CRuby answers `5`, and the now-mapped clause prints it. `test_ptr_array_nil_elem_read_*`
/`_store_*` (5), `test_poly_step_*` (2), `test_dynamic_send*` (2) and
`test_boxed_*` (5) are the same shape: a missing arm in a boxed helper surfacing
as NoMethodError.

21 wrong answers for 15 gains is precisely the trade the 2026-12-02 BLOCKERS row
records for iteration 964 ("claiming these clauses turned 42 of the 201
sole-obstacle programs into wrong answers for 17 gains"), and the intervening
rungs only moved the split from 12/24 to 15/21. **The claim is therefore not
landed**: `cr_exc_declared_class` keeps NoMethodError, with the new numbers in
its comment. A sound claim needs per-body proof (a boxed-helper arm census), not
a raise-class census.

## Experiment 4 — does the rename alone break a PASS?

The rename changes an exception's class, which is observable only where the
exception is caught or its class printed:

* the 95 baselined PASS programs whose source rescues
  `ArgumentError|NoMethodError|NameError|StandardError|Exception` → **95 PASS**
  (a program with a `rescue NoMethodError` clause cannot be in this set, because
  the clause is still refused — the two variants are identical on it).
* 14 `poly_dispatch`/`dynamic_send`/`boxed_send` PASSes + the 11 canaries →
  **25 PASS**, with `test_rescue_no_method_error_typo` REFUSED exactly as at
  baseline.
* the 111 flip programs → **0 emit** with the claim closed.

## Result

0 PASS moved, 0 verdicts moved, 2,901 programs re-emitted with Ruby's raise
class at the dispatch seams: a latent-divergence fix in the shape of iterations
558/561/680, landed because the whole-corpus A/B says nothing else changes.

## Recorded stand-down

Crystal has no `StandardError`, so a program that reopens
`class NoMethodError < StandardError` now attaches to the prelude shim instead of
failing to compile. That program is out of the subset; nothing detects it from
the emitter (the superclass name resolves to nothing in both cases).

## What the next rung needs (the 111)

Not another gate on the rescue operand — a census of the *bodies*: the boxed
helpers `sp_to_i_any` (Time), the nil-element `ptr_array` reads/stores, the boxed
`step`, `dynamic_send`, `sp_box_send`'s Symbol/Struct arms. Each DIFF in the 21
above names one such missing arm. With ~10 of those arms in, the same A/B is
worth repeating; until then the honest answer stays the named refusal. The
cheapest discriminator is the 21-program list in this note: a rung that turns
three of them PASS without a new DIFF is the first real slice.
