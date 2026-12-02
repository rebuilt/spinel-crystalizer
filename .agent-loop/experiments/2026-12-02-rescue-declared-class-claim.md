# The `rescue NoMethodError` bucket: a blanket claim measured, and the static
# `to_sym` fold that replaced it (iteration n190, 2026-12-02)

## Question

`cr_emit_rescue_head` maps a rescue clause's class through `cr_exception_name`
and then DROPS the name when `cr_exc_declared_class` says the emitter declares
that class itself (`NoMethodError`, `NameError`, `TypeError`, `RangeError`), so
the clause is refused with "the exception class 'X' has no Crystal equivalent to
catch". The recorded reason is that a builtin operation's Crystal exception is
not Ruby's class at every site, so mapping the clause would silently miss.

The assigned item asked whether a PER-PROGRAM proof could claim the clause: the
protected body's every raising operation is one the emitter itself raises as
`NoMethodError`.

## Method

Cheapest discriminating program: let the claim through behind an env var
(`SPINEL_CR_XCLAIM=1` skips the `cr_exc_declared_class` drop; the patch was
reverted before landing) and measure the whole bucket through the corpus harness
against the adopted baseline (`test/crystal_corpus_baseline.txt`).

A fresh `SPINEL_CRYSTAL_WHYS=1` sweep over all 9,159 corpus programs gives the
bucket sizes (a program is counted when the class refusal is its FIRST reason):

| class | programs |
|---|---|
| NoMethodError | 162 |
| TypeError | 89 |
| NameError | 36 |
| RangeError | 19 |

(Of these, 71 NoMethodError-first and 37 TypeError-first are the program's ONLY
obstacle.)

## Result (claim enabled)

| bucket | PASS | DIFF | BUILDFAIL | REFUSED |
|---|---|---|---|---|
| NoMethodError-first (162) | 12 | 24 | 80 | 46 |
| TypeError/NameError/RangeError-first (144) | 10 | 30 | 57 | 47 (1 HANG) |

Every one of the 54 DIFFs is a REFUSED→DIFF step against the baseline: the body
had a latent wrong emission that the refusal was hiding, and the claim merely
exposes it. Examples (each a DIFFERENT rung, none of them the clause):

- `test_boxed_to_i_nomethod`: the mixed-array `to_i` dispatch has no `Time` arm,
  so it raises `NoMethodError` where CRuby answers `5` (the typed
  `Time#to_i` is correct; only the poly arm is missing `Time`).
- `test_boxed_struct_size`: the poly `size`/`length` arm raises for a Struct
  read out of a mixed Array where CRuby answers the member count.
- `test_poly_step_blockless` / `test_poly_step_int_and_float`: the boxed `step`
  value is a Crystal iterator whose `inspect` differs.
- `test_ptr_array_nil_elem_{read,store}_{begin,case,elsif_ladder}`: the nil
  element read/store of a boxed array.
- `test_dynamic_send` / `test_dynamic_send_symbol_constants`: the last dynamic
  `send` arm.
- plus `module_private_attr_reader`, `exception_cause_user_reader`,
  `str_concat_raise_operand`, `string_bang_nil_local_raises`,
  `index_read_under_size_local`, `float_elem_binary_nil`,
  `optional_global_receiver_hold`, `nil_guard_post_test_loop`,
  `unreferenced_class_switch_callers`, `class_eval_text_call_before_def_raises`.

## Conclusion

No per-program proof can be honest here without also proving each body's
SEMANTICS, not just its raise classes: the DIFF above is raised by the emitter's
OWN `NoMethodError` (the `sp_to_i_any` fallback), so "every raising operation is
one the emitter raises as NoMethodError" holds for it and the program still
answers wrong. The bucket's real prerequisite is raise-site fidelity plus the
individual body rungs (the row already parked in `BLOCKERS.md` since
2026-10-28), so the deliberate refusal stands.

The `TypeError` sibling is not better: 7 of its first-obstacle programs reach
`TypeError`-only refusals but 0 of them pass with the claim, and the wider
144-program family shows the same 30 DIFFs.

## What landed instead: the static `to_sym` fold

`Symbol#to_sym` is the identity in Ruby, and `"lit".to_sym` names a compile-time
Symbol; Crystal only has compile-time Symbols, so both shapes are exactly
spellable and everything else keeps its honest refusal. Probe (byte-identical to
CRuby 4.0.9): `""`, `"a b"`, `"x?"`, `"[]="`, `"+@"`, `"1a"`, `"é"` and
`:a`/`:"q"` receivers all answer the same text. A literal whose content has a NUL
byte stays refused (the bare/quoted test reads the content as a C string).

Corpus measurement: the 136-program `to_sym`/`intern` subset reports **17 PASS,
2 BUILDFAIL, 117 REFUSED, 0 DIFF**; against the baseline the only transitions
are `test_empty_symbol_literal` REFUSED→PASS and the two `object_id` programs
(`test_object_id_boxed_immediate`, `test_object_id_symbol_distinct`)
REFUSED→BUILDFAIL, which move to their next seam (`object_id` on a Symbol). The
emission manifest delta is exactly those three programs.
