# 2026-11-02 — a top-level method named like a Crystal macro is named (exposure → refusal)

Iteration 526. Frontier item (1): the `struct a` exposure iteration 525's
class-body rung created (`test_const_hash_seed_widened_by_store`).

## Measurement

The emitted failure was not `struct a` after all — it was a macro EXPANSION:

    There was a problem expanding macro 'record'
    In p.cr:1807:  record("a", "1")
    Called macro defined in /usr/share/crystal/src/macros.cr:64

The program defines `def record(name, v)` at TOP LEVEL and calls it; Crystal's
built-in `record` macro wins at every call site, so the method can never be
called. (The earlier `struct a` line came from the same expansion.)

## Change (narrowed twice by measurement)

A top-level method whose name is a Crystal macro is now refused by name. The first
cut listed `record`, `getter`, `setter`, `property`, `delegate`, `macro`,
`annotation`, `lib`, `fun` and turned FIVE baselined PASSes into refusals
(`test_implicit_alloc_site_holder_*`, `test_string_handle_through_mutating_callee`,
`test_empty_array_const`, `test_module_const_array_widen`) — Crystal's class-body
macros do NOT expand at a top-level call, so those programs are fine. The second
cut kept the whole list but used `class_id <= 0` for "top level", which also
matched class-method scopes (`def self.record` inside a class is fine). The landed
form is `record` ONLY, and `class_id < 0` for the top-level test.

## Result

`test_const_hash_seed_widened_by_store` is REFUSED again (its baseline status), so
iteration 525's class-body rung now reads **3 REFUSED→PASS and 0 exposures**;
manifest delta is exactly that one program. The class-body risky gate also refuses
a body statement that calls such a macro-named method.

Gate green (`JOBS=12`: build, refusal gate, emission manifest regenerated with that
one row, DIFF inventory, ledger agree=107 refuse=19 diverge=2).

Expected at HEAD: **PASS 1,471**, DIFF **86**, BUILDFAIL **317**, REFUSED **7,283**.
